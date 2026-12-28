#include "cli/report.h"
#include "cli/image.h"

namespace Flua {

const char *json_bool(bool b) {
  return b ? "true" : "false";
}

String quoted(StringView text) {
  String result = "\"";
  for (unsigned char c : text) {
    if (c == '"' || c == '\\') {
      result += '\\';
      result += c;
    } else if (c < 32) {
      const char hex[] = "0123456789abcdef";
      result += "\\u00";
      result += hex[c >> 4];
      result += hex[c & 15];
    } else result += c;
  }
  result += '"';
  return result;
}

const char *runtime_mode(bool direct, const Libraries &libs) {
  return direct ? "direct" : libs.all ? "full" : "selected";
}

static void report_path(const AOT::Scalar::Plan &plan) {
  std::printf("{\"inputs\":[");
  bool first = true;
  for (auto &v : plan.assumptions) {
    using Request = AOT::Scalar::Request;
    bool memory = v.request.kind == Request::MemoryError;
    std::printf("%s{\"index\":%lld,\"conversion\":\"%s\",\"type\":\"%s\"", first ? "" : ",", (long long)v.request.index,
                memory                                ? "memory-error"
                : v.request.kind == Request::Presence ? "presence"
                : v.request.exact && !v.request.radix ? "math.tointeger"
                                                      : "tonumber",
                memory                           ? (v.type == AOT::Scalar::TextPtr ? "match" : "other")
                : v.type == AOT::Scalar::Int     ? "integer"
                : v.type == AOT::Scalar::Float   ? "float"
                : v.type == AOT::Scalar::TextPtr ? "string"
                                                 : "nil");
    if (v.bounded_digits) std::printf(",\"decimal_digits_max\":18");
    if (v.request.radix) std::printf(",\"base\":%d", v.request.radix);
    if (v.valid_utf8) std::printf(",\"utf8\":true");
    if (v.maximum != 0x7fffffffffffffffLL) std::printf(",\"maximum\":%lld", (long long)v.maximum);
    if (v.minimum != (-0x7fffffffffffffffLL - 1)) std::printf(",\"minimum\":%lld", (long long)v.minimum);
    std::putchar('}');
    first = false;
  }
  std::putchar(']');
  auto field = [](const char *name, size_t count) { std::printf(",\"%s\":%zu", name, count); };
  field("stdin_loops", plan.line_streams);
  field("utf8_iterators", plan.unicode_scans);
  field("byte_patterns", plan.scans.size() - plan.unicode_scans - plan.line_streams);
  field("pattern_sequences", plan.sequence_scans);
  field("substitutions", plan.substitutions.size());
  field("searches", plan.searches.size());
  field("tables", plan.tables.size());
  field("carried_fields", plan.carried_fields);
  field("arrays", plan.buffers.size());
  field("affine_accesses", plan.affine_accesses);
  field("dynamic_arrays", plan.dynamic_buffers);
  field("boolean_arrays", plan.boolean_buffers);
  field("array_stack_bytes", plan.stack_bytes);
  field("array_heap_bytes", plan.heap_bytes);
  field("coroutines", plan.tasks.size());
  field("yields", plan.suspensions);
  field("metamethod_calls", plan.meta_calls);
  field("reflection_calls", plan.reflection_calls);
  field("frame_queries", plan.frame_queries);
  field("suspended_queries", plan.suspended_queries);
  field("local_writes", plan.local_writes);
  field("dictionaries", plan.dictionaries.size());
  field("dictionary_reductions", plan.dictionary_reductions);
  field("record_arrays", plan.layouts.size());
  field("array_moves", plan.moves.size());
  field("growable_arrays", plan.growing.size());
  field("checked_integer_conversions", plan.integer_parses);
  field("checked_byte_reads", plan.byte_checks);
  field("borrowed_slices", plan.borrows.size());
  field("array_sorts", plan.array_sorts);
  field("owned_strings", plan.owned_texts - plan.length_only - plan.streamed_count);
  field("length_only_strings", plan.length_only);
  field("streamed_strings", plan.streamed_count);
  field("folded_calls", plan.pure_calls);
  field("branch_depth", plan.branch_depth);
  field("field_merges", plan.field_merges);
  field("record_replacements", plan.replacements);
  field("inlined_loop_calls", plan.proven_helpers);
  field("collector_operations", plan.gc_operations);
  field("numeric_flows", plan.flows.size());
  field("traced_collections", plan.traced_collections);
  field("traced_threads", plan.traced_threads);
  field("traced_callers", plan.traced_callers);
  field("cleared_weak_entries", plan.cleared_weak_entries);
  field("collected_finalizers", plan.collected_finalizers);
  field("rooted_at_shutdown", plan.rooted_shutdown ? plan.finalizers.size() : 0);
  field("weak_tables", plan.weak_tables);
  field("finalizer_registrations", plan.finalizers.size() + plan.collected_finalizers);
  field("script_loads", plan.script_loads);
  field("fused_generators", plan.fused_generators);
  field("fused_resumes", plan.fused_resumes);
  field("other_loops", plan.backedges_ir.size());
  field("native_for_loops", plan.loops.size());
  field("expanded_for_loops", plan.expanded_loops);
  field("steps", plan.steps.size());
  std::putchar('}');
}

void report(const Bundle &bundle, const AOT::ProgramPlan &paths, const Libraries &libs, bool loader,
            const AOT::Specializations &specs, bool forced, const String &key) {
  auto &plan = paths.report();
  std::printf("{\"version\":1,\"key\":\"%s\",\"target\":\"%s\",\"mode\":\"%s\",\"interpreter\":%s,"
              "\"libraries\":%s,\"forced\":%s,\"blocker\":",
              key.c_str(), Ftl::target_name().c_str(), runtime_mode(plan.direct, libs), json_bool(loader),
              plan.direct ? "null"
              : libs.all  ? "\"all\""
                          : quoted(libs.names).c_str(),
              json_bool(forced));
  if (plan.direct || forced || !plan.stopped) std::printf("null");
  else {
    std::printf(
      "{\"op\":\"%s\",\"line\":%d,\"id\":%d,\"pc\":%d,\"reason\":%s,\"global\":%s,\"budget\":%s}", plan.stopped->name,
      plan.stopped->line, plan.stopped_proto, plan.stopped_pc, quoted(plan.reason()).c_str(),
      plan.missing_global.empty() ? "null" : quoted(plan.missing_global).c_str(), json_bool(plan.exhausted()));
  }
  std::printf(",\"conditional\":%s,\"paths\":[", json_bool(paths.conditional));
  if (paths.specialized) {
    bool first = true;
    for (auto &v : paths.versions) {
      if (!first) std::putchar(',');
      report_path(v);
      first = false;
    }
  } else if (plan.direct) report_path(plan);
  std::printf("],\"modules\":[");
  for (const auto &u : bundle.units)
    std::printf("%s{\"name\":%s,\"source\":%s,\"kind\":\"%s\",\"base\":%d,\"count\":%d,\"syntax_error\":%s}",
                u.base ? "," : "", u.name.empty() ? "null" : quoted(u.name).c_str(), quoted(u.path).c_str(),
                u.kind == Bundle::Literal ? "literal"
                : u.kind == Bundle::File  ? "file"
                : u.base                  ? "module"
                                          : "entry",
                u.base, u.bc.count, json_bool(u.diagnostic != nullptr));
  std::printf("],\"c_modules\":[");
  for (size_t j = 0; j < bundle.native.size(); j++) {
    auto &c = bundle.native[j];
    std::printf("%s{\"name\":%s,\"source\":%s,\"opener\":%s}", j ? "," : "", quoted(c.name).c_str(),
                quoted(c.path).c_str(), quoted(c.open).c_str());
  }
  std::printf("],\"functions\":[");
  int count = 0, loops = 0;
  for (int j = 0; j < bundle.image.count; j++) {
    const auto &p = bundle.image.protos[j];
    std::printf("%s{\"id\":%d,\"name_hint\":%s,\"parent\":%d,\"line\":%d,\"parameters\":%d,\"vararg\":%s,"
                "\"upvalues\":%d,\"instructions\":%d,\"guarded_variants\":",
                j ? "," : "", j, p.name_hint ? quoted(p.name_hint).c_str() : "null", p.parent, p.line, p.params,
                json_bool(p.vararg), p.upvalues, p.count);
    size_t variants = 0;
    if (!plan.direct) {
      const auto &entry = specs.entries[j];
      variants = entry.use_unary ? (entry.unary.self < 0 && !entry.unary.early ? 2 : 1) : entry.variants.size();
    }
    if (variants) ++count;
    int rank = -1;
    if (!plan.direct && variants && !specs.entries[j].variants.empty()) rank = specs.entries[j].variants[0].flow.rank;
    std::printf("%zu,\"string_inputs\":%zu,\"sequence_inputs\":%s,\"recursive_parameter\":", variants,
                variants ? specs.entries[j].texts.size() : size_t(0), json_bool(variants && specs.entries[j].sequence));
    if (rank < 0) std::printf("null");
    else std::printf("%d", rank);
    std::printf(",\"unguarded_parameters\":[");
    if (variants && specs.entries[j].unused) {
      bool comma = false;
      for (int k = 0; k < p.params; k++)
        if (specs.entries[j].unused & (1u << k)) {
          std::printf("%s%d", comma ? "," : "", k + 1);
          comma = true;
        }
    }
    std::printf("],\"numeric_guards\":[");
    if (!plan.direct && variants) {
      bool comma = false;
      const auto &entry = specs.entries[j];
      for (const auto &v : entry.variants) {
        if (entry.inputs.empty()) continue;
        std::printf("%s\"", comma ? "," : "");
        for (unsigned k = 0; k < entry.inputs.size(); k++)
          std::putchar((v.convertible & (1u << k)) ? 'n' : (v.floating & (1u << k)) ? 'f' : 'i');
        std::putchar('"');
        comma = true;
      }
    }
    std::printf("],\"callsite_signatures\":[");
    if (!plan.direct) {
      bool comma = false;
      for (auto mask : specs.entries[j].inferred) {
        std::printf("%s\"", comma ? "," : "");
        for (int k = 0; k < p.params; k++)
          std::putchar(mask & (1u << k) ? 'f' : 'i');
        std::putchar('"');
        comma = true;
      }
    }
    std::printf("],\"loop_signature\":");
    if (!plan.direct && specs.entries[j].loop_signature) {
      std::putchar('"');
      for (int k = 0; k < p.params; k++)
        std::putchar(specs.entries[j].loop_signature & (1u << k) ? 'f' : 'i');
      std::putchar('"');
    } else std::printf("null");
    std::printf(",\"loops\":[");
    if (!plan.direct) {
      bool first = true;
      for (auto &site : specs.regions[j].sites) {
        ++loops;
        std::printf("%s{\"pc\":%d,\"line\":%d,\"iterator\":%s,\"utf8\":%s,\"updated_fields\":%d,"
                    "\"variants\":%zu,\"callee_guards\":%zu}",
                    first ? "" : ",", site.first, p.ops[site.first].line, json_bool(site.iterator),
                    json_bool(site.unicode), site.updated_fields, site.variants.size(), site.callees.size());
        first = false;
      }
    }
    std::printf("]}");
  }
  std::printf("],\"guarded_functions\":%d,\"guarded_loops\":%d}\n", count, loops);
}

}
