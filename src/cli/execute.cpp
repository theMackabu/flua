#include "cli/command.h"
#include "cli/driver.h"
#include <cstdlib>
#include <unistd.h>

namespace Flua::Cli {

struct Workspace {
  String dir;
  Vec<String> paths;

  bool create(const String &output) {
    String parent;
    if (output.empty()) {
      const char *tmp = std::getenv("TMPDIR");
      parent = tmp && *tmp ? tmp : "/tmp";
    } else {
      auto slash = output.rfind('/');
      parent = slash == String::npos ? "." : output.substr(0, slash);
    }
    String pattern = parent + "/.flua.XXXXXX";
    if (!mkdtemp(pattern.data())) return false;
    dir = pattern;
    return true;
  }

  String path(const char *name) {
    paths.push_back(dir + "/" + name);
    return paths.back();
  }

  ~Workspace() {
    for (auto &file : paths)
      unlink(file.c_str());
    if (!dir.empty()) rmdir(dir.c_str());
  }
};

static bool headers(Workspace &work) {
  static const char lua[] = {
#embed "../../vendor/lua/lua.h"
  };
  static const char config[] = {
#embed "../../vendor/lua/luaconf.h"
  };
  static const char aux[] = {
#embed "../../vendor/lua/lauxlib.h"
  };
  static const char lib[] = {
#embed "../../vendor/lua/lualib.h"
  };
  auto write = [&](const char *name, const char *bytes, size_t size) {
    FILE *file = std::fopen(work.path(name).c_str(), "wb");
    if (!file) return false;
    auto n = std::fwrite(bytes, 1, size, file);
    return !std::fclose(file) && n == size;
  };
  return write("lua.h", lua, sizeof lua) && write("luaconf.h", config, sizeof config) &&
         write("lauxlib.h", aux, sizeof aux) && write("lualib.h", lib, sizeof lib);
}

int Command::execute() {
  auto &o = build;
  bool assembly = o.mode == "asm";
  bool binary = o.mode == "build" || o.mode == "dump";
  bool to_file = !run && !binary && o.output != "/dev/stdout";
  if (!run && !to_file && !assembly && o.mode != "size" && o.c_modules.empty()) return compile(o);

  Workspace work;
  if (!work.create(to_file ? o.output : "")) return error("create temporary directory");
  if (!o.c_modules.empty()) {
    if (!headers(work)) return error("write Lua headers");
    o.lua_headers = work.dir;
  }
  if (run) o.output = work.path("program");
  if (assembly || o.mode == "size") o.listing = work.path("image");
  String staged = to_file ? work.path("result") : "";
  int pid = fork();
  if (!pid) {
    if (!redirect_output(staged)) _exit(error("redirect compiler output"));
    int status = compile(o);
    if (std::fflush(stdout)) status = error("write compiler output");
    _exit(status);
  }
  int status = wait_for(pid);
  if (status) return status;
  if (run) return run_program(*this);
  if (assembly) status = disassemble(o, target, staged);
  if (!status && to_file && std::rename(staged.c_str(), o.output.c_str())) return error("write " + o.output);
  return status;
}

}
