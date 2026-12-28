#include "cli/report.h"

namespace Flua {

void explain(const Bundle &bundle, const AOT::ProgramPlan &paths, const Libraries &libs,
             const AOT::Specializations &specs, const AOT::Feedback &feedback, bool loader, bool aot_only,
             bool compat) {
  const auto &plan = paths.report();
  auto plural = [](size_t count) { return count == 1 ? "" : "s"; };
  if (!feedback.hints.empty())
    std::printf("Read %zu profiled type signature%s.\n", feedback.hints.size(), plural(feedback.hints.size()));
  if (!bundle.native.empty())
    std::printf("Linked %zu C modules from %zu source files.\n", bundle.native.size(), bundle.c_sources.size());
  if (!bundle.modules.empty())
    std::printf("Bundled %zu Lua module%s.\n", bundle.modules.size(), plural(bundle.modules.size()));
  if (bundle.scripts())
    std::printf("Embedded %zu files and %zu literal chunks.\n", bundle.files.size(), bundle.literals.size());
  if (plan.direct) {
    std::puts("Lua runtime omitted.");
    if (paths.specialized) {
      bool text = false;
      for (auto &node : paths.tree)
        text |= node.request.text_test();
      std::printf("Proved all %zu %sinput paths.\n", paths.versions.size(), text ? "" : "numeric ");
    }
    if (plan.owned_texts)
      std::printf("Native strings: %d materialized, %d length-only, %d streamed.\n",
                  plan.owned_texts - plan.length_only - plan.streamed_count, plan.length_only, plan.streamed_count);
    if (plan.array_sorts || !plan.moves.empty())
      std::printf("Lowered %d integer sort%s and %zu array move%s.\n", plan.array_sorts, plural(plan.array_sorts),
                  plan.moves.size(), plural(plan.moves.size()));
    if (!plan.growing.empty())
      std::printf("Collected filtered results in %zu growable array%s.\n", plan.growing.size(),
                  plural(plan.growing.size()));
    if (plan.reflection_calls)
      std::printf("Resolved %d reflection operation%s.\n", plan.reflection_calls, plural(plan.reflection_calls));
    if (plan.frame_queries)
      std::printf("Inspected %d frame%s, including %d suspended, and wrote %d local%s.\n", plan.frame_queries,
                  plural(plan.frame_queries), plan.suspended_queries, plan.local_writes, plural(plan.local_writes));
    if (plan.script_loads) std::printf("Resolved %d script load%s.\n", plan.script_loads, plural(plan.script_loads));
    if (plan.pure_calls)
      std::printf("Folded %d string or UTF-8 operation%s.\n", plan.pure_calls, plural(plan.pure_calls));
    if (!plan.substitutions.empty())
      std::printf("Compiled %zu pattern substitution%s.\n", plan.substitutions.size(),
                  plural(plan.substitutions.size()));
    if (!plan.searches.empty())
      std::printf("Compiled %zu string search%s.\n", plan.searches.size(), plan.searches.size() == 1 ? "" : "es");
    if (plan.line_streams)
      std::printf("Streamed %zu standard input loop%s.\n", plan.line_streams, plan.line_streams == 1 ? "" : "s");
    size_t patterns = plan.scans.size() - plan.unicode_scans - plan.line_streams;
    if (patterns)
      std::printf("Specialized %zu byte-pattern iterator%s with borrowed slices.\n", patterns, plural(patterns));
    if (plan.unicode_scans)
      std::printf("Specialized %zu UTF-8 iterator%s.\n", plan.unicode_scans, plural(plan.unicode_scans));
    if (plan.gc_operations)
      std::printf("Resolved %d collector operation%s without heap measurements.\n", plan.gc_operations,
                  plural(plan.gc_operations));
    if (plan.weak_tables) std::printf("Tracked %d weak table%s.\n", plan.weak_tables, plan.weak_tables == 1 ? "" : "s");
    if (plan.traced_collections)
      std::printf("Modeled %d explicit collection%s. Cleared %d weak entr%s and ran %d finalizer%s.\n",
                  plan.traced_collections, plural(plan.traced_collections), plan.cleared_weak_entries,
                  plan.cleared_weak_entries == 1 ? "y" : "ies", plan.collected_finalizers,
                  plural(plan.collected_finalizers));
    if (plan.traced_threads || plan.traced_callers)
      std::printf("Traced %d coroutine root set%s and %d caller frame%s across collections.\n", plan.traced_threads,
                  plural(plan.traced_threads), plan.traced_callers, plural(plan.traced_callers));
    if (!plan.finalizers.empty())
      std::printf("Scheduled %zu finalizer%s for shutdown.\n", plan.finalizers.size(), plural(plan.finalizers.size()));
    if (plan.tasks.size() > size_t(plan.fused_generators)) {
      auto flattened = plan.tasks.size() - plan.fused_generators;
      std::printf("Flattened %zu coroutine%s with %d yield%s.\n", flattened, plural(flattened), plan.suspensions,
                  plural(plan.suspensions));
    }
    if (plan.fused_generators)
      std::printf("Fused %d coroutine generator loop%s.\n", plan.fused_generators,
                  plan.fused_generators == 1 ? "" : "s");
    if (plan.proven_helpers)
      std::printf("Inlined %d loop call%s with local effects.\n", plan.proven_helpers, plural(plan.proven_helpers));
    if (plan.meta_calls)
      std::printf("Resolved %d local metamethod call%s.\n", plan.meta_calls, plural(plan.meta_calls));
    if (!plan.tables.empty())
      std::printf("Eliminated %zu local table%s.\n", plan.tables.size(), plan.tables.size() == 1 ? "" : "s");
    if (plan.carried_fields)
      std::printf("Kept %d numeric field%s in loop registers.\n", plan.carried_fields, plural(plan.carried_fields));
    if (plan.field_merges)
      std::printf("Merged %d numeric field update%s across branches.\n", plan.field_merges,
                  plan.field_merges == 1 ? "" : "s");
    if (plan.replacements)
      std::printf("Replaced %d loop-carried record%s with numeric fields.\n", plan.replacements,
                  plural(plan.replacements));
    if (!plan.backedges_ir.empty())
      std::printf("Kept %zu numeric while, repeat or goto loop%s.\n", plan.backedges_ir.size(),
                  plan.backedges_ir.size() == 1 ? "" : "s");
    if (!plan.flows.empty())
      std::printf("Compiled %zu numeric control-flow function%s.\n", plan.flows.size(),
                  plan.flows.size() == 1 ? "" : "s");
    if (!plan.dictionaries.empty())
      std::printf("Stored %zu string-keyed table%s in native dictionaries.\n", plan.dictionaries.size(),
                  plan.dictionaries.size() == 1 ? "" : "s");
    if (plan.dictionary_reductions)
      std::printf("Proved %d dictionary reduction%s independent of traversal order.\n", plan.dictionary_reductions,
                  plural(plan.dictionary_reductions));
    if (!plan.layouts.empty())
      std::printf("Split %zu array%s of records into field buffers.\n", plan.layouts.size(),
                  plan.layouts.size() == 1 ? "" : "s");
    if (plan.affine_accesses)
      std::printf("Proved %d shifted or reversed subscript%s in range.\n", plan.affine_accesses,
                  plural(plan.affine_accesses));
    if (plan.dynamic_buffers)
      std::printf("Sized %zu buffer%s from input at runtime.\n", plan.dynamic_buffers,
                  plan.dynamic_buffers == 1 ? "" : "s");
    if (!plan.buffers.empty())
      std::printf("Stored %zu dense array%s natively (%zu stack bytes, %zu fixed heap bytes).\n", plan.buffers.size(),
                  plan.buffers.size() == 1 ? "" : "s", plan.stack_bytes, plan.heap_bytes);
    if (!plan.loops.empty() || plan.expanded_loops)
      std::printf("Kept %zu native loop%s and expanded %d short loop%s.\n", plan.loops.size(),
                  plan.loops.size() == 1 ? "" : "s", plan.expanded_loops, plan.expanded_loops == 1 ? "" : "s");
  } else {
    if (paths.conditional)
      std::printf("Bypass Lua on %zu proven input paths. Other inputs start the runtime.\n", paths.versions.size());
    if (libs.all) std::puts("Lua runtime with all libraries.");
    else std::printf("Lua runtime with selected libraries: %s\n", libs.names.c_str());
    if (loader) std::puts("Runtime-loaded chunks use Lua 5.5.1.");
    else if (aot_only) std::puts("Runtime loading disabled by --aot-only.");
    else std::puts("Runtime loader omitted (unreachable).");
    specs.explain(bundle.image);
    if (!compat && plan.exhausted()) std::puts("Reached the analysis budget.");
    else if (!compat && plan.stopped) {
      std::printf("Scalar analysis stopped at %s on line %d in %s (lua_proto_%d, pc %d).\n", plan.stopped->name,
                  plan.stopped->line, bundle.unit_for(plan.stopped_proto).path.c_str(), plan.stopped_proto,
                  plan.stopped_pc);
      std::puts(plan.reason());
    }
    if (!compat && !plan.missing_global.empty()) std::printf("Needs Lua global '%s'.\n", plan.missing_global.c_str());
  }
  if (plan.attempts > 1)
    std::printf("Tried %d plans, up to %d iterations per expanded loop.\n", plan.attempts, plan.expansion_limit);
}

}
