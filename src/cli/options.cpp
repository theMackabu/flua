#include "cli/command.h"
#include "flua-config.h"
#include <sys/stat.h>
#include <unistd.h>

namespace Flua::Cli {

[[noreturn]] void fail(const String &message) {
  std::fprintf(stderr, "flua: %s\n", message.c_str());
  std::exit(2);
}

void usage(FILE *stream) {
  static const char text[] = {
#embed "help.txt"
  };
  std::fwrite(text, 1, sizeof text, stream);
}

bool same_file(const String &a, const String &b) {
  struct stat x{}, y{};
  return !stat(a.c_str(), &x) && !stat(b.c_str(), &y) && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}

void Command::parse(int argc, char **argv) {
  auto &o = build;
  target = Ftl::target_name();
  int i = 1;
  bool explicit_build = false, has_input = false;
  if (argc > 1) {
    StringView first = argv[1];
    if (first == "run" || first == "build" || first == "check") {
      run = first == "run";
      explicit_build = first == "build";
      if (first == "check") o.mode = "check";
      ++i;
    }
  }
  auto mode = [&](const char *name) {
    if (!o.mode.empty() && o.mode != name) fail("choose one output mode");
    o.mode = name;
  };
  auto input = [&](const char *source) {
    if (has_input) fail("expected a single entry file");
    o.input = source;
    has_input = true;
  };
  bool training = false;
  for (; i < argc; ++i) {
    StringView arg = argv[i];
    auto equal = arg.find('=');
    StringView key = arg.substr(0, equal);
    auto value = [&]() -> String {
      if (equal != StringView::npos && equal + 1 < arg.size()) return String(arg.substr(equal + 1));
      if (equal == StringView::npos && i + 1 < argc && *argv[i + 1]) return argv[++i];
      fail("expected a value after " + String(key));
    };
    if (arg == "--licenses") {
      static const char notices[] = {
#embed "../../LICENSE.txt"
        , '\n',
#embed "../../vendor/license/FTLC-LICENSE"
        , '\n',
#embed "../../vendor/license/LUA-LICENSE"
        , '\n',
#embed "YYJSON-LICENSE"
      };
      std::fwrite(notices, 1, sizeof notices, stdout);
      std::exit(0);
    }
    if (arg == "--help" || arg == "-h") {
      help = true;
      return;
    } else if (arg == "--list-targets") {
      list = true;
      return;
    } else if (arg == "--") {
      while (++i < argc)
        arguments.emplace_back(argv[i]);
      break;
    } else if (arg == "--version" || arg == "-v") version = true;
    else if (arg == "-O0") o.level = 0;
    else if (arg == "-O3") o.level = 3;
    else if (arg == "-Os") o.level = 2;
    else if (arg.starts_with("-O")) fail("unsupported optimization level " + String(arg) + " (choose -O0, -O3 or -Os)");
    else if (arg == "-o") o.output = value();
    else if (arg == "-e") {
      if (++i >= argc || o.input_mode == "binary") fail("-e expects source");
      input(argv[i]);
      o.input_mode = "expression";
    } else if (arg == "--from-bytecode") {
      if (o.input_mode == "expression") fail("-e expects source");
      o.input_mode = "binary";
    } else if (key == "--target") target = value();
    else if (key == "--docker-image") image = value();
    else if (key == "--dir" || key == "--env") {
      wasi.emplace_back(key);
      wasi.push_back(value());
    } else if (arg == "--list-bytecode") mode("list");
    else if (arg == "--list-modules") {
      mode("modules");
      o.discover = true;
    } else if (arg == "--emit-bytecode") mode("dump");
    else if (arg == "--report-json") mode("report");
    else if (arg == "--size-report") mode("size");
    else if (arg == "--explain-runtime") mode("explain");
    else if (arg == "-S" || arg == "--emit-asm") mode("asm");
    else if (arg == "--emit-ir") mode("ir");
    else if (arg == "--emit-opt-ir") mode("opt-ir");
    else if (arg == "--profile") o.profile = true;
    else if (key == "--profile-use") {
      training = true;
      o.profiles.push_back(value());
    } else if (key == "--profile-report") {
      mode("profile-report");
      o.profiles.push_back(value());
    } else if (arg == "--stats") o.stats = true;
    else if (arg == "--symbols") o.symbols = true;
    else if (arg == "--strip") o.strip = true;
    else if (arg == "--bundle") o.discover = true;
    else if (arg == "--bundle-loads") o.loads = true;
    else if (arg.starts_with("-I") || key == "--module-dir") {
      o.discover = true;
      o.dirs.push_back(arg.starts_with("-I") && arg.size() > 2 ? String(arg.substr(2)) : value());
    } else if (arg.starts_with("-D")) o.c_defines.push_back(arg.size() > 2 ? String(arg.substr(2)) : value());
    else if (key == "--module") o.modules.push_back(value());
    else if (key == "--embed-file") o.files.push_back(value());
    else if (key == "--c-module") o.c_modules.push_back(value());
    else if (key == "--c-source") o.c_sources.push_back(value());
    else if (key == "--c-include") o.c_dirs.push_back(value());
    else if (arg == "-fdefer-ts") o.defer_ts = true;
    else if (arg == "--no-runtime") o.direct = true;
    else if (arg == "--aot-only") o.aot_only = true;
    else if (arg == "--compat") o.compat = true;
    else if (arg == "-" || !arg.starts_with("-")) input(argv[i]);
    else fail("unknown option " + String(arg));
  }
  if (target == "native") target = host;
  if (version) return;
  if (!has_input) {
    usage(stderr);
    std::exit(2);
  }
  if (o.mode.empty()) o.mode = "build";
  if (!explicit_build && o.mode == "build" && o.output.empty() && (o.input_mode == "expression" || o.input == "-"))
    run = true;
  if (training && o.mode == "profile-report") fail("choose either --profile-use or --profile-report");
  validate();
}

void Command::validate() {
  auto &o = build;
  const String &mode = o.mode;
  bool binary = mode == "build", assembly = mode == "asm";
  if (o.compat && (o.direct || o.aot_only)) fail("--compat conflicts with --aot-only and --no-runtime");
  if ((o.compat || o.direct || o.aot_only) && (mode == "list" || mode == "dump"))
    fail("runtime options apply to executable and IR builds");
  if (!image.empty() && (!run || !target.ends_with("-linux") || image.front() == '-'))
    fail("--docker-image requires a Linux run and a local image name");
  if (!wasi.empty() && (!run || !target.ends_with("-wasi"))) fail("--dir and --env require a WASI run");
  if (!run && !arguments.empty()) fail("arguments after -- require run");
  if (run && (!binary || !o.output.empty())) fail("run requires an executable build without -o");
  if (mode == "check" && !o.output.empty()) fail("check does not write a file");
  if (o.symbols && !binary && !assembly && mode != "size") fail("--symbols requires a build or size report");
  if (o.stats && !binary && !assembly) fail("--stats requires a build or disassembly");
  bool profile_mode = binary || assembly || mode == "size" || mode == "ir" || mode == "opt-ir";
  if (o.profile && !profile_mode) fail("--profile requires a build or IR listing");
  if (!o.profiles.empty() && mode != "profile-report" && !profile_mode && mode != "report" && mode != "explain")
    fail("--profile-use requires a build or analysis");
  if (o.output.empty() && !run) {
    if (mode == "dump") o.output = "a.luac";
    else if (!binary) o.output = "-";
    else if (target.ends_with("-wasi")) o.output = "a.wasm";
    else if (target == "x64-windows") o.output = "a.exe";
    else o.output = "a.out";
  }
  struct stat info{};
  if (o.input_mode != "expression" && o.input != "-") {
    if (stat(o.input.c_str(), &info) || !S_ISREG(info.st_mode) || access(o.input.c_str(), R_OK))
      fail("cannot read " + o.input);
    if (o.output != "-" && same_file(o.input, o.output)) fail("refusing to overwrite the input file");
  }
  if (run) {
    if (target != host && target.ends_with("-linux") && image.empty())
      fail("cross-compile " + target + " with -o or use run --docker-image IMAGE");
    if (target == "a64-macos" && target != host) fail("cross-compile a64-macos with -o, then run on macOS");
    if (target == "x64-windows") fail("cross-compile x64-windows with -o, then run on Windows");
  } else if (o.output == "-") o.output = "/dev/stdout";
  else {
    if (!stat(o.output.c_str(), &info) && S_ISDIR(info.st_mode)) fail("output is a directory");
    for (auto &p : o.profiles)
      if (same_file(o.output, p)) fail("refusing to overwrite an input profile");
  }
  o.script_argv = !image.empty();
  if (assembly) o.symbols = true;
}

}
