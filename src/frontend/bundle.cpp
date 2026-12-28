#include "frontend/bundle.h"
#include "frontend/discovery.h"
#include "support/common.h"
#include <sys/stat.h>

namespace Flua {

size_t Bundle::scripts() const {
  return files.size() + literals.size();
}

Bundle::~Bundle() {
  for (auto &u : units)
    bc_free(&u.bc);
}

const Bundle::Unit &Bundle::unit_for(int id) const {
  for (size_t i = units.size(); i > 0; i--)
    if (units[i - 1].base <= id) return units[i - 1];
  return units[0];
}

bool Bundle::builtin(StringView name) {
  for (StringView n : {"_G", "package", "coroutine", "debug", "io", "math", "os", "string", "table", "utf8"})
    if (name == n) return true;
  return false;
}

bool Bundle::valid_name(StringView name) {
  return !name.empty() && name.front() != '.' && name.back() != '.' && name.find("..") == StringView::npos &&
         name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") ==
           StringView::npos;
}

bool Bundle::check_file(const String &path) const {
  struct stat src{}, dst{};
  if (::stat(path.c_str(), &src) != 0 || !S_ISREG(src.st_mode)) return fail("cannot read " + path);
  if (!output.empty() && output != "-" && ::stat(output.c_str(), &dst) == 0 && src.st_dev == dst.st_dev &&
      src.st_ino == dst.st_ino)
    return fail("refusing to overwrite " + path);
  return true;
}

bool Bundle::add_c_source(String path) {
  if (!check_file(path)) return false;
  String full = Ftl::real_path(path.c_str());
  for (auto &old : c_sources)
    if (old == full) return true;
  c_sources.push_back(full);
  return true;
}

bool Bundle::load_native(const BuildOptions &options) {
  if (options.c_modules.empty()) {
    if (!options.c_sources.empty() || !options.c_dirs.empty() || !options.c_defines.empty() || options.defer_ts)
      return fail("C options require --c-module");
    return true;
  }
  for (auto &spec : options.c_modules) {
    auto eq = spec.find('=');
    if (eq == String::npos || !eq || eq + 1 == spec.size()) return fail("--c-module expects NAME=FILE");
    String name = spec.substr(0, eq), path = spec.substr(eq + 1);
    if (!valid_name(name) || name.find('-') != String::npos || builtin(name))
      return fail("invalid C module name '" + name + "'");
    if (modules.count(name)) return fail("duplicate module '" + name + "'");
    String symbol = "luaopen_" + name;
    for (char &c : symbol)
      if (c == '.') c = '_';
    for (auto &old : native)
      if (old.open == symbol) return fail("duplicate C opener '" + symbol + "'");
    if (!add_c_source(path)) return false;
    native.push_back({name, symbol, path});
  }
  for (auto &path : options.c_sources)
    if (!add_c_source(path)) return false;
  c_defer = options.defer_ts;
  if (c_defer) c_predefs += "#define __STDC_DEFER_TS25755__ 1\n";
  for (const auto &d : options.c_defines) {
    auto equal = d.find('=');
    String key = d.substr(0, equal);
    if (key.empty() || (key[0] >= '0' && key[0] <= '9') ||
        key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != String::npos ||
        d.find_first_of("\n\r") != String::npos)
      return fail("expected -DNAME or -DNAME=VALUE");
    c_predefs += "#define " + key + " " + (equal == String::npos ? String("1") : d.substr(equal + 1)) + "\n";
  }
  c_dirs.push_back(options.lua_headers);
  for (auto &path : options.c_dirs)
    c_dirs.push_back(path);
  for (auto &path : c_dirs) {
    struct stat info{};
    if (::stat(path.c_str(), &info) != 0 || !S_ISDIR(info.st_mode))
      return fail("invalid C include directory '" + path + "'");
  }
  return true;
}

bool Bundle::add(String name, String path, bool binary, bool expression, Kind kind) {
  if (kind == File) {
    if (name.empty() || name.find_first_of("\r\n") != String::npos || path == "-")
      return fail("invalid embedded filename");
    if (files.count(name)) return fail("duplicate embedded file '" + name + "'");
    files[name] = int(units.size());
  } else if (!name.empty()) {
    if (modules.count(name)) return fail("duplicate module '" + name + "'");
    if (builtin(name)) return fail("built-in module '" + name + "' cannot be replaced by a bundle");
    if (!valid_name(name)) return fail("invalid module name '" + name + "'");
  }
  if (!expression && path != "-" && !check_file(path)) return false;
  if (kind == Module && !name.empty()) modules[name] = int(units.size());
  units.push_back({std::move(name), std::move(path)});
  auto &u = units.back();
  u.kind = kind;
  if (kind == File) {
    int status = bc_load_script(&u.bc, u.path.c_str(), nullptr, 0, &u.diagnostic);
    if (!status) return false;
    if (status < 0) {
      files.erase(u.name);
      bc_free(&u.bc);
      units.pop_back();
      return true;
    }
  } else if (!bc_load(&u.bc, u.path.c_str(), binary, expression)) return false;
  if (expression) u.path = "(command line)";
  index_unit(u);
  return true;
}

void Bundle::index_unit(Unit &u) {
  u.base = int(protos.size());
  for (int j = 0; j < u.bc.count; j++) {
    protos.push_back(u.bc.protos[j]);
    if (protos.back().parent >= 0) protos.back().parent += u.base;
  }
}

bool Bundle::fail(const String &message) {
  std::fprintf(stderr, "flua: %s\n", message.c_str());
  return false;
}

bool Bundle::add_root(const String &path) {
  String canonical = Ftl::real_path(path.c_str());
  struct stat st{};
  if (canonical.empty() || ::stat(canonical.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))
    return fail("invalid module directory '" + path + "'");
  if (canonical.back() != '/') canonical += '/';
  for (const auto &old : roots)
    if (old == canonical) return true;
  roots.push_back(std::move(canonical));
  return true;
}

bool Bundle::resolve(const String &name, const String &from, int line, bool optional) {
  if (builtin(name) || modules.count(name)) return true;
  for (auto &c : native)
    if (c.name == name) return true;
  if (!valid_name(name))
    return optional || fail(from + ":" + std::to_string(line) + ": unsupported module name '" + name + "'");
  String rel = name;
  for (char &c : rel)
    if (c == '.') c = '/';
  for (const auto &root : roots) {
    for (auto suffix : {".lua", "/init.lua"}) {
      String path = Ftl::real_path((root + rel + suffix).c_str());
      if (path.empty()) continue;
      if (!path.starts_with(root))
        return fail("module '" + name + "' resolves outside " + root + " (use --module to include it explicitly)");
      return add(name, path);
    }
  }
  return optional || fail(from + ":" + std::to_string(line) + ": module '" + name + "' not found (use -I or --module)");
}

bool Bundle::add_literal(const String &source, const String &from, int line) {
  if (literals.count(source) || source.size() > 0x7fffffff) return true;
  Unit u;
  int ok = bc_load_script(&u.bc, nullptr, source.data(), source.size(), &u.diagnostic);
  if (ok <= 0) {
    bc_free(&u.bc);
    return ok < 0 || fail("cannot compile literal source from " + from);
  }
  u.kind = Literal;
  u.name = "load#" + std::to_string(literals.size() + 1);
  u.source = source;
  u.path = from + ":" + std::to_string(line);
  index_unit(u);
  literals[source] = int(units.size());
  units.push_back(std::move(u));
  return true;
}

bool Bundle::resolve_file(const String &name) {
  if (name.empty() || files.count(name) || name[0] == '/' || name.find('\0') != String::npos) return true;
  for (const auto &root : roots) {
    auto path = Ftl::real_path((root + name).c_str());
    if (path.empty()) continue;
    if (!path.starts_with(root))
      return fail("script '" + name + "' resolves outside " + root + " (use --embed-file for an explicit mapping)");
    return add(name, path, false, false, File);
  }
  return true;
}

bool Bundle::discover(size_t index, const BuildOptions &options) {
  String from = units[index].path;
  SourceScan sources(units[index].bc);
  for (const auto &ref : sources.requests) {
    if (ref.kind == SourceScan::Require) {
      if (options.discover && !resolve(String(ref.key), from, ref.line, ref.optional)) return false;
    } else if (options.loads) {
      if (ref.kind == SourceScan::Load) {
        if (!add_literal(String(ref.key), from, ref.line)) return false;
      } else if (!resolve_file(String(ref.key))) return false;
    }
  }
  return true;
}

bool Bundle::load(const BuildOptions &options, const char *input, StringView kind, const char *out) {
  output = out;
  strip = options.strip;
  reuse_dumps = options.loads || !options.files.empty();
  if (!add("", input, kind == "binary", kind == "expression")) return false;
  for (auto &spec : options.modules) {
    auto eq = spec.find('=');
    if (eq == String::npos || !eq || eq + 1 == spec.size() || spec.substr(eq + 1) == "-")
      return fail("--module expects NAME=FILE");
    if (!add(spec.substr(0, eq), spec.substr(eq + 1))) return false;
  }
  for (auto &spec : options.files) {
    auto eq = spec.find('=');
    if (eq == String::npos || !eq || eq + 1 == spec.size() || spec.substr(eq + 1) == "-")
      return fail("--embed-file expects NAME=FILE");
    if (!add(spec.substr(0, eq), spec.substr(eq + 1), false, false, File)) return false;
  }
  if (!load_native(options)) return false;
  if (options.discover || options.loads) {
    for (auto &dir : options.dirs)
      if (!add_root(dir)) return false;
    String path = kind == "expression" ? "." : input;
    auto slash = path.rfind('/');
    if (!add_root(slash == String::npos ? "." : path.substr(0, slash + 1))) return false;
    for (size_t i = 0; i < units.size(); ++i)
      if (!discover(i, options)) return false;
  }
  image.protos = protos.data();
  image.count = int(protos.size());
  return true;
}

bool Bundle::dump(bool strip) {
  for (auto &u : units)
    if (!u.diagnostic && (!bc_dump(&u.bc, strip) || u.bc.length > 0x7fffffff))
      return fail("cannot serialize " + u.path);
  return true;
}

void Bundle::list() const {
  for (auto &u : units)
    std::printf("%s%s\t%s\t%d\t%d\n",
                u.kind == File      ? "file:"
                : u.kind == Literal ? "source:"
                                    : "",
                u.name.empty() ? "<main>" : u.name.c_str(), u.path.c_str(), u.base, u.bc.count);
  for (auto &c : native)
    std::printf("%s\t%s\tC\t%s\n", c.name.c_str(), c.path.c_str(), c.open.c_str());
}

}
