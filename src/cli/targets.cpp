#include "cli/command.h"
#include "flua-config.h"
#include "support/common.h"
#include <unistd.h>

namespace Flua::Cli {

struct Installation {
  String self, directory, configured;
  bool checkout = false;

  explicit Installation(const char *argv0) {
    self = Ftl::real_path(Ftl::executable_path().c_str());
    if (self.empty()) self = Ftl::real_path(argv0);
    auto slash = self.rfind('/');
    directory = slash == String::npos ? "." : self.substr(0, slash);
    checkout = !access((directory + "/meson-private/coredata.dat").c_str(), F_OK) &&
               Ftl::read_regular_file(directory + "/targets", configured);
    while (!configured.empty() && (configured.back() == '\n' || configured.back() == '\r'))
      configured.pop_back();
  }

  String binary(const String &name) const {
    if (name == Ftl::target_name()) return self;
    return directory + (name == primary ? "/flua" : "/flua-" + name);
  }

  bool available(const String &name) const {
    if (name == Ftl::target_name()) return true;
    if (checkout && (" " + configured + " ").find(" " + name + " ") == String::npos) return false;
    String path = binary(name);
    return !access(path.c_str(), X_OK) && !same_file(self, path);
  }

  String hint(const String &name) const {
    String targets = configured;
    if ((" " + configured + " ").find(" " + name + " ") == String::npos) targets += " " + name;
    for (char &c : targets)
      if (c == ' ') c = ',';
    return "-Dtargets=" + targets;
  }

  void list() const {
    for (auto &entry : catalog) {
      String state = "not installed";
      if (available(entry.name)) state = "installed";
      else if (checkout) state = "build with Meson (" + hint(entry.name) + ")";
      std::printf("%s\t%s\n", entry.name, state.c_str());
    }
  }
};

int main(int argc, char **argv) {
  Command cmd;
  cmd.parse(argc, argv);
  if (cmd.help) {
    usage(stdout);
    return 0;
  }
  if (cmd.list) {
    Installation(argv[0]).list();
    return 0;
  }
  for (auto &entry : catalog)
    if (cmd.target == entry.name) cmd.platform = entry.platform;
  if (cmd.platform.empty()) fail("unsupported target " + cmd.target);
  if (cmd.target != Ftl::target_name()) {
    Installation install(argv[0]);
    if (!install.available(cmd.target)) {
      if (install.checkout)
        fail("build " + cmd.target + " with meson setup --reconfigure \"" + install.directory + "\" " +
             install.hint(cmd.target) + " && meson compile -C \"" + install.directory + "\"");
      fail("this installation does not include the " + cmd.target + " backend");
    }
    String path = install.binary(cmd.target);
    argv[0] = path.data();
    execv(path.c_str(), argv);
    fail("cannot execute " + path);
  }
  if (cmd.version) {
    String label = host;
    if (cmd.target != host) label += " -> " + cmd.target;
    std::printf("FLua %s (%s, Lua %s, FTLC %s)\n", version, label.c_str(), lua_version, revision);
    return 0;
  }
  return cmd.execute();
}

}
