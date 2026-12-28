#include "scalar/paths.h"
#include "scalar/lower.h"

namespace Flua::AOT {

const Scalar::Plan &ProgramPlan::report() const {
  return specialized && !conditional ? versions.front() : root;
}

ProgramPlan::ProgramPlan(const Bundle &bundle, bool force_runtime) : root(bundle, force_runtime) {
  if (root.direct || force_runtime || !root.split_input) return;
  expand(root, {});
  specialized = !versions.empty();
  if (!specialized) {
    conditional = false;
    tree.clear();
  }
}

int ProgramPlan::expand(Scalar::Plan &plan, const Vec<Fact> &facts) {
  cost += int(plan.steps.size()) + 32768 - plan.budget;
  if (tree.size() >= 24 || cost > 131072 || plan.exhausted()) {
    conditional = true;
    return -1;
  }
  int id = int(tree.size());
  tree.emplace_back();
  if (plan.direct) {
    if (plan.has_input_guards()) {
      if (!conditional) root.stop_reason = "An input can fail a range or UTF-8 check on the direct path.";
      conditional = true;
    }
    tree[id].leaf = int(versions.size());
    versions.push_back(std::move(plan));
    return id;
  }
  if (!plan.split_input || facts.size() >= 3) {
    if (!conditional && !facts.empty()) {
      root.stopped = plan.stopped;
      root.stopped_proto = plan.stopped_proto;
      root.stopped_pc = plan.stopped_pc;
      root.stop_reason = plan.stop_reason;
      root.missing_global = plan.missing_global;
    }
    conditional = true;
    return -1;
  }
  tree[id].request = plan.request;
  for (auto tag : {Scalar::Int, Scalar::Float, Scalar::Nil}) {
    if (tag == Scalar::Float && (plan.request.exact || plan.request.text_test())) continue;
    Vec<Fact> next = facts;
    auto type = plan.request.text_test() && tag == Scalar::Int ? Scalar::TextPtr : tag;
    next.push_back({plan.request, type});
    Scalar::Plan candidate(*plan.bundle, false, next);
    int child = expand(candidate, next);
    if (tag == Scalar::Nil) tree[id].nil = child;
    else if (tag == Scalar::Int) tree[id].integer = child;
    else tree[id].number = child;
  }
  return id;
}

bool ProgramPlan::needs(StringView name) const {
  if (!specialized || conditional) return Scalar::Lowering{root}.needs(name);
  if (name == "flua_parse_input" || name == "flua_argument") return true;
  if (name == "flua_matching_argument") {
    for (const auto &path : tree)
      if (path.request.kind == Scalar::Request::MemoryError) return true;
    return false;
  }
  for (auto &v : versions)
    if (Scalar::Lowering{v}.needs(name)) return true;
  return false;
}

void ProgramPlan::emit(Emitter &out, int index, BB *fallback_entry) const {
  if (index < 0) {
    out.b().branch(nullptr, fallback_entry);
    return;
  }
  const auto &path = tree[index];
  if (path.leaf >= 0) {
    Scalar::Lowering lowering{versions[path.leaf]};
    lowering.guard_inputs(out, fallback_entry);
    lowering.lower_steps(out);
    if (auto *report = IR::find_function(out.m, "flua_profile_direct")) out.call(report, {out.integer(path.leaf)});
    out.ret(out.integer(0));
    return;
  }
  const auto &req = path.request;
  if (req.text_test()) {
    auto *arg =
      out.call(helper(out.m, "flua_argument"), {out.args[0], out.args[1], out.b().constant(Ty::I64, req.index)});
    if (req.kind == Scalar::Request::MemoryError) {
      auto *message = bc_memory_message();
      arg = out.call(helper(out.m, "flua_matching_argument"), {arg, out.bytes(message, std::strlen(message))});
    }
    auto *present = out.f.new_block();
    auto *missing = out.f.new_block();
    out.b().branch(out.b().cmp(Op::Ne, arg, out.b().constant(IR::ptr_ty, 0)), present, missing);
    out.here = missing;
    out.args.push_back(nullptr);
    emit(out, path.nil, fallback_entry);
    out.args.pop_back();
    out.here = present;
    out.args.push_back(arg);
    emit(out, path.integer, fallback_entry);
    out.args.pop_back();
    return;
  }
  auto *slot = out.f.new_inst(Op::Alloca, IR::ptr_ty);
  slot->imm = 8;
  slot->set_align(8);
  out.f.blocks[0]->insert_at(0, slot);
  Node *fallback =
    req.has_default ? out.bytes(req.fallback.data(), req.fallback.size()) : out.b().constant(IR::ptr_ty, 0);
  auto *value =
    out.call(helper(out.m, "flua_parse_input"), {out.args[0], out.args[1], out.b().constant(Ty::I64, req.index),
                                                 fallback, out.integer(req.radix ? req.radix : int(req.exact)), slot});
  auto *valid = out.f.new_block();
  auto *missing = out.f.new_block();
  out.b().branch(out.b().cmp(Op::Ne, value, out.integer(0)), valid, missing);
  out.here = missing;
  out.args.push_back(nullptr);
  emit(out, path.nil, fallback_entry);
  out.args.pop_back();
  out.here = valid;
  if (!req.exact) {
    auto *integer = out.f.new_block();
    auto *real = out.f.new_block();
    out.b().branch(out.b().cmp(Op::Eq, value, out.integer(1)), integer, real);
    out.here = real;
    out.args.push_back(out.b().load(Ty::F64, Ty::F64, slot));
    emit(out, path.number, fallback_entry);
    out.args.pop_back();
    out.here = integer;
  }
  out.args.push_back(out.b().load(Ty::I64, Ty::I64, slot));
  emit(out, path.integer, fallback_entry);
  out.args.pop_back();
}

void ProgramPlan::lower(IR::Module &m) const {
  if (!specialized) {
    Scalar::Lowering{root}.lower(m);
    return;
  }
  m.global_uses_ready = false;
  IR::Function *general = conditional ? m.main : nullptr;
  if (general) general->name = "lua_general";
  m.main = function(m, "main", {Ty::I32, Ty::I64});
  Emitter out(m, m.main);
  auto *fallback = general ? m.main->new_block() : nullptr;
  emit(out, 0, fallback);
  if (general) {
    out.here = fallback;
    out.ret(out.call(general, {out.args[0], out.args[1]}));
  }
  out.done();
}

}
