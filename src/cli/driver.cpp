#include "cli/driver.h"
#include "aot/lower.h"
#include "aot/runtime.h"
#include "backend/backend.h"
#include "cli/profile.h"
#include "cli/report.h"
#include "cli/statistics.h"

namespace Flua {

int compile(const BuildOptions &options) {
  StringView mode = options.mode, input_mode = options.input_mode;
  Statistics stats(options.stats || mode == "size");
  bool require_direct = options.direct, compat = options.compat;
#ifdef FLUA_INTERNAL_TESTS
  compat = true;
#endif
  const char *filename = options.input.c_str();
  int level = options.level;
  Bundle bundle;
  if (!bundle.load(options, filename, input_mode, options.output.c_str())) return 1;
  if (input_mode == "expression") filename = "(command line)";
  else if (StringView(filename) == "-") filename = "(stdin)";
  stats.parsed = stats.now();
  auto &program = bundle.image;
  bool bundled = bundle.units.size() > 1;
  bool has_native = !bundle.native.empty();
  if (has_native) compat = true;
  if (mode == "check" && !require_direct && !has_native) return 0;
  if (mode == "modules") {
    bundle.list();
    return 0;
  }
  if (mode == "list") {
    AOT::list(program);
    return 0;
  }
  if (mode == "dump") {
    if (bundled || has_native) {
      std::fprintf(stderr, "flua: a Lua bytecode file contains one chunk; build an executable for multiple modules\n");
      return 2;
    }
    if (!bundle.dump(options.strip)) return 1;
    auto &bc = bundle.units[0].bc;
    Ftl::write_output_file(options.output.c_str(), {StringView(bc.chunk, bc.length)}, false);
    return 0;
  }
  AOT::Feedback feedback;
  Profile profile;
  if (options.profile || mode == "report" || !options.profiles.empty()) feedback.key = AOT::Feedback::identify(bundle);
  if (!options.profiles.empty()) {
    if (!profile.load(bundle, feedback.key, options.profiles)) return 1;
    if (mode != "profile-report" && !profile.train(feedback)) return 1;
  }
  AOT::ProgramPlan paths(bundle, compat);
  const auto &plan = paths.report();
  if (mode == "profile-report") {
    profile.show(bundle, paths, compat);
    return require_direct && !plan.direct ? 1 : 0;
  }
  if (require_direct && !plan.direct && mode != "explain" && mode != "report") {
    std::fprintf(stderr, "%s: --no-runtime could not prove the Lua runtime can be omitted", filename);
    if (plan.exhausted()) std::fputs(" (analysis budget reached)", stderr);
    else if (plan.stopped) std::fprintf(stderr, " (%s on line %d)", plan.stopped->name, plan.stopped->line);
    if (!plan.missing_global.empty()) std::fprintf(stderr, " for global '%s'", plan.missing_global.c_str());
    std::fprintf(stderr, ". %s\n", plan.reason());
    return 1;
  }
  if (mode == "check" && !has_native) return 0;
  Libraries libs;
  AOT::Specializations specs;
  if (!plan.direct) {
    if (!compat) libs.analyze(bundle);
    specs.analyze(program, feedback, libs.can_remove_allocations());
  }
  bool loader = !plan.direct && !options.aot_only && libs.loader;
  stats.analyzed = stats.now();
  if (mode == "report") {
    report(bundle, paths, libs, loader, specs, compat, feedback.key);
    return require_direct && !plan.direct ? 1 : 0;
  }
  if (mode == "explain") {
    explain(bundle, paths, libs, specs, feedback, loader, options.aot_only, compat);
    return require_direct && !plan.direct ? 1 : 0;
  }
  if (!plan.direct && !bundle.dump(options.strip)) return 1;
  auto m = runtime(level, paths, libs, loader, bundled && !plan.direct, options.profile ? program.count : 0, bundle,
                   feedback.key);
  if (mode == "check") return 0;
  if (!plan.direct) AOT::lower(m, bundle, specs, !libs.all && !libs.coroutines, level == 3);
  if (plan.direct || paths.conditional) paths.lower(m);
  if (options.script_argv) AOT::use_script_argv(m);
  m.popcnt = Ftl::target_popcnt_is_baseline;
  m.fma = Ftl::target_fma_is_baseline;
  Ftl::Backend::CodegenOptions co;
  co.optimize = level > 0;
  co.input = filename;
  co.cxx = false;
  co.symbols = options.symbols;
  co.debug = options.symbols;

  if (mode == "ir" || mode == "opt-ir") {
    if (mode == "opt-ir") IR::optimize(m, level, nullptr);
    for (const auto *f : m.funcs)
      if (f == m.main || f->name == "lua_enter" || f->name == "lua_general" || f->name.starts_with("lua_proto_"))
        IR::print(*f, stdout);
    return 0;
  }
  stats.ir(m);
  Ftl::Backend::Executable exe(co);
  IR::optimize(m, level, &exe);
  stats.code(m);
  const char *output = mode == "asm" || mode == "size" ? options.listing.c_str() : options.output.c_str();
  if (!*output) return 2;
  exe.write(output);
  stats.show(output, bundle, runtime_mode(plan.direct, libs), loader, mode == "size");
  return 0;
}

}
