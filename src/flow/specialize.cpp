#include "flow/specialize.h"
#include "scalar/lower.h"

namespace Flua::AOT {

Ty Specializations::Variant::type(unsigned j) const {
  return floating & (1u << j) ? Ty::F64 : Ty::I64;
}

void Specializations::emit(int j, Emitter &out) {
  entries[j].emit(out);
}

bool Specializations::Candidate::text(int source) {
  if (source == 256) return false;
  if (!contains(texts, source)) texts.push_back(source);
  return texts.size() <= 4;
}

void Specializations::Candidate::emit_body(Emitter &out, Variant &variant, const InputGuard &guard,
                                           const Vec<Node *> &lengths, BB *general) {
  String name = out.f.name;
  Vec<Node *> args;
  for (unsigned j = 0; j < inputs.size(); j++) {
    Ty ty = variant.type(j);
    name += ty == Ty::I64 ? "_i64" : "_f64";
    if (variant.convertible & (1u << j)) args.push_back(guard.number(out, j));
    else args.push_back(inputs[j].key == sequence_key ? guard.slots[j] : out.b().load(ty, ty, guard.slots[j]));
  }
  for (size_t j = 0; j < texts.size(); j++) {
    name += "_str";
    args.push_back(out.call(helper(out.m, "flua_rt_string_data"), {out.args[1], out.integer(texts[j])}));
    args.push_back(lengths[j]);
  }
  auto *f = function(out.m, name, {});
  for (auto *arg : args)
    f->params.push_back(arg->ty);
  auto &plan = variant.body;
  if (variant.flow.recursive()) {
    auto &graph = variant.flow;
    auto *bounded = out.f.new_block();
    auto ir = out.b();
    ir.branch(ir.cmp(Op::Sle, args[graph.rank], ir.constant(Ty::I64, NumericFlow::max_rank)), bounded, general);
    out.here = bounded;
    f->name += "_rec";
    f->ret_ty = graph.result;
    Emitter native(out.m, f);
    graph.emit(native);
    native.done();
    auto *result = out.call_range(f, args);
    auto *finish = helper(out.m, f->ret_ty == Ty::I64 ? "flua_rt_result_i64" : "flua_rt_result_f64");
    out.ret(out.call(finish, {out.args[0], out.args[1], result}));
    return;
  }
  if (!plan.direct) {
    f->name += "_flow";
    f->params.push_back(Ty::I64);
    args.push_back(out.args[1]);
    Emitter native(out.m, f);
    variant.flow.emit(native);
    native.done();
    auto *count = out.call_range(f, args);
    auto *success = out.f.new_block();
    out.b().branch(out.b().cmp(Op::Ne, count, out.integer(0)), success, general);
    out.here = success;
    out.ret(out.call(helper(out.m, "flua_rt_finish_results"), {out.args[0], out.args[1], count}));
    return;
  }
  bool many = plan.results.size() > 1;
  if (many) {
    f->params.push_back(Ty::I64);
    args.push_back(out.args[1]);
  } else f->ret_ty = plan.results[0].tag == Scalar::Int ? Ty::I64 : Ty::F64;
  Emitter native(out.m, f);
  auto values = Scalar::Lowering{plan}.lower_steps(native);
  if (many) {
    for (unsigned k = 0; k < plan.results.size(); k++) {
      auto *n = values[plan.results[k].id];
      const char *setter = n->ty == Ty::I64 ? "flua_rt_put_i64" : "flua_rt_put_f64";
      native.call(helper(out.m, setter), {native.args.back(), native.integer(k), n});
    }
    native.ret(native.integer(int(plan.results.size())));
  } else native.ret(values[plan.results[0].id]);
  native.done();
  auto *result = out.call_range(f, args);
  const char *finish = many                   ? "flua_rt_finish_results"
                       : f->ret_ty == Ty::I64 ? "flua_rt_result_i64"
                                              : "flua_rt_result_f64";
  out.ret(out.call(helper(out.m, finish), {out.args[0], out.args[1], result}));
}

void Specializations::Candidate::emit(Emitter &out) {
  auto &args = out.args;
  if (use_unary) {
    auto *kind = out.call(helper(out.m, "flua_rt_numeric"), {args[0], args[1], args[2], out.integer(unary.self)});
    out.numeric(unary, kind, Ty::I64);
    if (!unary.early && unary.self < 0) out.numeric(unary, kind, Ty::F64);
    return;
  }
  if (variants.empty()) return;
  auto *fresh = out.call(helper(out.m, "flua_rt_fresh"), {args[0], args[1], args[2]});
  for (auto &math : maths)
    fresh = out.b().make(Op::And, Ty::I32, {fresh, math.check(out)});
  for (auto &str : strings)
    fresh = out.b().make(Op::And, Ty::I32, {fresh, str.check(out)});
  if (self >= 0) {
    auto *same = out.call(helper(out.m, "flua_rt_self"), {args[1], out.integer(self)});
    fresh = out.b().make(Op::And, Ty::I32, {fresh, same});
  }
  BB *check = out.f.new_block(), *general = out.f.new_block();
  out.b().branch(out.b().cmp(Op::Ne, fresh, out.integer(0)), check, general);
  out.here = check;
  Vec<Node *> lengths;
  for (int source : texts) {
    auto *n = out.call(helper(out.m, "flua_rt_string_length"), {args[1], out.integer(source)});
    lengths.push_back(n);
    auto *next = out.f.new_block();
    out.b().branch(out.b().cmp(Op::Sge, n, out.b().constant(Ty::I64, 0)), next, general);
    out.here = next;
  }
  InputGuard guard(out, inputs);
  for (auto &variant : variants) {
    BB *hit = out.f.new_block(), *miss = out.f.new_block();
    out.b().branch(guard.match(out, variant.floating, variant.convertible), hit, miss);
    out.here = hit;
    emit_body(out, variant, guard, lengths, general);
    out.here = miss;
  }
  out.b().branch(nullptr, general);
  out.here = general;
}

void Specializations::analyze(const BCProgram &bc, const Feedback &feedback, bool local_heap) {
  entries.resize(bc.count);
  regions.resize(bc.count);
  int remaining = 24576;
  CallSites calls(bc);
  for (int j = 1; j < bc.count; j++)
    entries[j].analyze(bc, j, remaining, feedback, local_heap, calls);
  int region_budget = 24576;
  for (int j = 0; j < bc.count; j++) {
    if (entries[j].use_unary || !entries[j].variants.empty()) continue;
    regions[j].analyze(bc, j, region_budget, feedback, local_heap);
  }
}

void Specializations::explain(const BCProgram &bc) const {
  int count = 0;
  for (int j = 0; j < bc.count; j++)
    regions[j].explain(bc.protos[j], j);
  for (auto &entry : entries)
    if (entry.use_unary || !entry.variants.empty()) ++count;
  std::printf("Guarded native entries for %d of %d nested functions.\n", count, bc.count - 1);
  for (int j = 1; j < bc.count; j++) {
    auto &entry = entries[j];
    if (!entry.use_unary && entry.variants.empty()) continue;
    std::printf("  lua_proto_%d (line %d)", j, bc.protos[j].line);
    if (entry.records) std::printf("  local records");
    if (!entry.texts.empty())
      std::printf("  %zu borrowed string%s", entry.texts.size(), entry.texts.size() == 1 ? "" : "s");
    if (entry.sequence) std::printf("  checked array reads");
    if (entry.unused) std::printf("  unused parameters omitted");
    if (entry.recursive) std::printf("  bounded recursion");
    else if (entry.self >= 0) std::printf("  tail loop");
    if (entry.use_unary) std::printf("  i64%s", entry.unary.self < 0 && !entry.unary.early ? "  f64" : "");
    else {
      for (auto &variant : entry.variants) {
        if (!variant.body.direct) std::printf("  flow");
        for (unsigned k = 0; k < entry.inputs.size(); k++) {
          std::printf("%s%s", k ? "," : " ",
                      variant.convertible & (1u << k) ? "number"
                      : variant.type(k) == Ty::I64    ? "i64"
                                                      : "f64");
        }
      }
    }
    std::puts("");
  }
}

}
