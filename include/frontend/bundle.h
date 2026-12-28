#pragma once

#include "cli/options.h"
#include "frontend/bytecode.h"

namespace Flua {

struct Bundle {
  enum Kind { Module, File, Literal };
  struct Unit {
    String name, path;
    BCProgram bc{};
    int base = 0;
    Kind kind = Module;
    String source;
    const char *diagnostic = nullptr;
  };
  struct Native {
    String name, open, path;
  };
  Vec<Native> native;
  Vec<String> c_sources, c_dirs;
  String c_predefs;
  bool c_defer = false;
  Vec<Unit> units;
  Vec<BCProto> protos;
  BCProgram image{};
  UnorderedMap<String, int> modules;
  UnorderedMap<String, int> files;
  UnorderedMap<String, int> literals;
  size_t scripts() const;
  bool reuse_dumps = false;
  Vec<String> roots;
  String output;
  bool strip = false;

  Bundle() = default;
  Bundle(const Bundle &) = delete;
  Bundle &operator=(const Bundle &) = delete;
  ~Bundle();
  const Unit &unit_for(int id) const;

  static bool builtin(StringView name);
  static bool valid_name(StringView name);
  bool check_file(const String &path) const;
  bool add_c_source(String path);
  bool load_native(const BuildOptions &options);
  bool add(String name, String path, bool binary = false, bool expression = false, Kind kind = Module);
  void index_unit(Unit &u);

  static bool fail(const String &message);
  bool add_root(const String &path);

  bool resolve(const String &name, const String &from, int line, bool optional);

  bool add_literal(const String &source, const String &from, int line);

  bool resolve_file(const String &name);

  bool discover(size_t index, const BuildOptions &options);

  bool load(const BuildOptions &options, const char *input, StringView kind, const char *out);

  bool dump(bool strip);
  void list() const;
};

}
