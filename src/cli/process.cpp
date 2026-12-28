#include "cli/command.h"
#include "support/common.h"
#include <cerrno>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

namespace Flua::Cli {

int error(const String &operation) {
  std::fprintf(stderr, "flua: %s: %s\n", operation.c_str(), std::strerror(errno));
  return 1;
}

bool redirect_output(const String &path) {
  if (path.empty()) return true;
  int file = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (file < 0) return false;
  if (file == STDOUT_FILENO) return true;
  int result = dup2(file, STDOUT_FILENO);
  close(file);
  return result >= 0;
}

int wait_for(int pid) {
  if (pid < 0) return error("fork");
  int status;
  while (waitpid(pid, &status, 0) < 0)
    if (errno != EINTR) return error("waitpid");
  return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

static int invoke(const String &program, Vec<String> args, const String &output = {}) {
  Vec<char *> argv;
  for (auto &arg : args)
    argv.push_back(arg.data());
  argv.push_back(nullptr);
  int pid = fork();
  if (pid != 0) return wait_for(pid);
  if (!redirect_output(output)) _exit(error("redirect"));
  execvp(program.c_str(), argv.data());
  error("cannot execute " + program);
  _exit(127);
}

static String find_tool(const char *name) {
  const char *env = std::getenv("PATH");
  if (!env || !*env) return {};
  String path = env;
  size_t at = 0;
  for (;;) {
    auto end = path.find(':', at);
    String dir = path.substr(at, end - at);
    String file = (dir.empty() ? "." : dir) + "/" + name;
    if (!access(file.c_str(), X_OK)) return file;
    if (end == String::npos) return {};
    at = end + 1;
  }
}

int disassemble(const BuildOptions &o, const String &target, const String &output) {
  if (target.ends_with("-wasi")) {
    String wasm = find_tool("wasm-tools");
    if (!wasm.empty()) return invoke(wasm, {wasm, "print", o.listing}, output);
    std::fprintf(stderr, "flua: Wasm disassembly needs wasm-tools\n");
    return 2;
  }
  String tool = find_tool("llvm-objdump");
  if (!tool.empty()) return invoke(tool, {tool, "-d", "--no-show-raw-insn", o.listing}, output);
  if (target == "a64-macos") {
    tool = find_tool("otool");
    if (!tool.empty()) return invoke(tool, {tool, "-tvV", o.listing}, output);
  }
  tool = find_tool("objdump");
  if (!tool.empty()) return invoke(tool, {tool, "-d", o.listing}, output);
  std::fprintf(stderr, "flua: native disassembly needs llvm-objdump or objdump\n");
  return 2;
}

int run_program(const Command &cmd) {
  auto &o = cmd.build;
  String name = o.input_mode == "expression" ? "(command line)" : o.input;
  String program = o.output;
  Vec<String> args;
  if (!cmd.image.empty()) {
    program = "docker";
    String bind = "type=bind,source=" + Ftl::real_path(o.output.c_str()) + ",target=/flua-app,readonly";
    args = {"docker",
            "run",
            "--rm",
            "-i",
            "--pull=never",
            "--network=none",
            "--platform=" + cmd.platform,
            "--read-only",
            "--tmpfs",
            "/tmp:rw,size=256m",
            "--mount",
            bind,
            "--entrypoint=/flua-app",
            cmd.image,
            name};
  } else if (cmd.target.ends_with("-wasi")) {
    static const char script[] = {
#embed "../../runtime/wasi.cjs"
    };
    program = "node";
    args = {"node", "--disable-warning=ExperimentalWarning"};
    struct rlimit stack{};
    if (!getrlimit(RLIMIT_STACK, &stack) && stack.rlim_cur >= 4096 * 1024) args.push_back("--stack-size=2048");
    args.insert(args.end(), {"-e", String(script, sizeof script), "--", "flua-wasi"});
    for (auto &arg : cmd.wasi)
      args.push_back(arg);
    args.insert(args.end(), {"--argv0", name, "--", o.output});
  } else args.push_back(name);
  for (auto &arg : cmd.arguments)
    args.push_back(arg);
  return invoke(program, std::move(args));
}

}
