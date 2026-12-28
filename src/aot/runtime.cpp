#include "aot/runtime.h"
#include <sys/stat.h>

namespace Flua {

namespace {
using namespace Ftl;

struct ModuleSources {
  IncludeFiles files;
  IncludePlan plan;
  Vec<u8> lines, foreign;
  Vec<String> sources;
  Vec<ProgramFiles::UnitFiles> units;
  Vec<Pair<StringView, StringView>> roots;
  Vec<u32> search;
  bool active = false;

  static String registrations(const Bundle &bundle) {
    if (bundle.native.empty()) return {};
    String result = "#define FLUA_C_MODULES(X)";
    for (auto &c : bundle.native)
      result += " X(\"" + c.name + "\", " + c.open + ")";
    result += '\n';
    return result;
  }

  StringView prepare(const Bundle &bundle, StringView runtime) {
    if (bundle.native.empty()) return runtime;
    active = true;
    plan.files = &files;
    plan.main_lines = &lines;
    plan.lib_image = lib_image;
    plan.lib_image_size = lib_image_size;
    plan.searches.push_back({{}, 0});
    plan.searches.push_back({bundle.c_dirs, 0});
    plan.search_cxx = {0, 0};
    Vec<String> targets{""};
    units.push_back({0, 1, 0, false, "<flua runtime>", {}});
    roots.push_back({{}, runtime});
    search.push_back(0);
    for (auto &file : bundle.c_sources)
      sources.push_back(read_file(file.c_str()));
    for (size_t i = 0; i < sources.size(); i++) {
      units.push_back({0, u32(i + 2), 0, false, bundle.c_sources[i], {}});
      roots.push_back({bundle.c_predefs, sources[i]});
      search.push_back(1);
    }
    plan.build_units(targets, units, roots, search);
    plan.text_moved = plan.text;
    diag_set_line_alias(&plan.line_alias);
    set_line_map(&plan.map);
    parse_setup.main_lines = &lines;
    parse_setup.foreign_lines = &foreign;
    parse_setup.defer_ts.resize(units.size(), 0);
    if (bundle.c_defer)
      for (size_t j = 1; j < units.size(); j++)
        parse_setup.defer_ts[j] = 1;
    lex_options.line_map = &plan.map;
    lex_options.spellings = true;
    lex_options.files = &plan;
    diag_set_end_lines(&plan.end_lines);
    return plan.text;
  }

  void after_lex(const Bundle &bundle) {
    if (!active) return;
    lex_options.files = nullptr;
    lex_options.spellings = false;
    if (bundle.c_defer)
      for (size_t j = 1; j < units.size(); j++)
        parse_setup.defer_ts[j] = 1;
    lex_options.line_map = nullptr;
    diag_set_line_order(&plan.order);
    struct stat out{}, in{};
    if (::stat(bundle.output.c_str(), &out) == 0 && S_ISREG(out.st_mode)) {
      for (auto &path : plan.paths)
        if (::stat(path.c_str(), &in) == 0 && in.st_dev == out.st_dev && in.st_ino == out.st_ino)
          fatal("refusing to overwrite C input {}", path);
    }
  }
  ~ModuleSources() {
    if (!active) return;
    set_line_map(nullptr);
    diag_set_line_alias(nullptr);
    diag_set_line_order(nullptr);
    diag_set_end_lines(nullptr);
    diag_set_unit_lines(nullptr);
    parse_setup.main_lines = nullptr;
    parse_setup.foreign_lines = nullptr;
  }
};

static const char output_helpers[] = {
#embed "../../runtime/output.c"
  ,
#embed "../../runtime/text.c"
  ,
#embed "../../runtime/dictionary.c"
  ,
#embed "../../runtime/lines.c"
  ,
#embed "../../runtime/arrays.c"
};
static const char number_helpers[] = {
#embed "../../runtime/numbers.c"
  ,
#embed "../../runtime/utf8.c"
};
static const char lua_runtime[] = {
#ifdef FLUA_INTERNAL_TESTS
#embed "lua-internal.c"
#else
#embed "lua-runtime.c"
#endif
};
}

IR::Module runtime(int level, const AOT::ProgramPlan &paths, const Libraries &libs, bool compat, bool bundle,
                   int profile, const Bundle &inputs, const String &key) {
  using namespace Ftl;
  const auto &plan = paths.report();
  LexResult lx;
  LibraryLoad load;
  lex_options.cxx = false;
  lex_options.optimize = level > 0;
  lex_options.optimize_size = level == 2;
  parse_setup.main_optional = true;
  set_diag_file("<flua runtime>");
  if (!load_library_image(lib_image, lib_image_size, false, false, {}, true, lx, load, true))
    fatal("FLua runtime image could not be loaded");
  String reduced = compat ? "#define FLUA_COMPAT 1\n" : libs.defines;
  if (!plan.direct) {
    UnorderedMap<String, bool> seen;
    for (const auto &p : inputs.protos)
      for (int pc = 0; pc < p.count; pc++) {
        String name = p.ops[pc].name;
        if (!seen[name]) {
          seen[name] = true;
          reduced += "#define FLUA_OP_" + name + " 1\n";
        }
      }
  }
  if (bundle) reduced += "#define FLUA_BUNDLE 1\n";
  if (bundle && inputs.scripts()) reduced += "#define FLUA_SCRIPTS " + std::to_string(inputs.scripts()) + "\n";
  if (!plan.direct && inputs.reuse_dumps) reduced += "#define FLUA_NATIVE_DUMP 1\n";
  if (profile) reduced += "#define FLUA_PROFILE 1\n#define FLUA_PROTOS " + std::to_string(profile) + "\n";
  if (profile) reduced += "#define FLUA_PROFILE_KEY \"" + key + "\"\n";
  reduced += ModuleSources::registrations(inputs);
  if (!plan.direct) reduced.append(lua_runtime, sizeof lua_runtime);
  reduced.append(number_helpers, sizeof number_helpers);
  if (plan.direct || paths.conditional) reduced.append(output_helpers, sizeof output_helpers);
  StringView src = reduced;
  ModuleSources modules;
  src = modules.prepare(inputs, src);
  diag_set_source(src.data(), src.size());
  lex(src, lx, false, place_library_tokens, &load);
  modules.after_lex(inputs);
  usize start = reload_library_for_pasted_names(load, lx);
  Program prog = parse(lx, start, false);
  if (diag_errors()) diag_finish();
  if (!inputs.native.empty() && prog.main) fatal("C modules may not define main");
  for (Func *f : prog.funcs)
    if (f->body &&
        (paths.needs(interner().name(f->name)) || (profile && interner().name(f->name) == "flua_profile_direct")))
      prog.roots.push_back(f);
  IR::LowerOptions lo;
  lo.link = true;
  Vec<IR::UndefinedUse> bad;
  lo.undefined = &bad;
  auto m = IR::lower(prog, lo);
  if (!bad.empty()) IR::report_undefined(prog, bad, nullptr);
  release_ast();
  return m;
}

}
