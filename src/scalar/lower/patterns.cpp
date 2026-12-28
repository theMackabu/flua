#include "scalar/lower.h"

namespace Flua::AOT::Scalar {

void Lowering::init_scan(Emitter &out, LoopIR &loop, const Scan &scan, const Vec<Node *> &values) const {
  if (scan.lines) return;
  if (scan.single_class()) {
    auto *mask = plan.known(scan.atoms[0].mask);
    loop.mask = out.bytes(mask->bytes, mask->length);
    loop.repeated = scan.atoms[0].repeated;
  } else if (!scan.utf8) {
    loop.matcher = compile_matcher(out.m, scan);
    loop.boundaries = out.f.new_inst(Op::Alloca, IR::ptr_ty);
    loop.boundaries->imm = 8 * scan.atoms.size();
    loop.boundaries->set_align(8);
    out.f.blocks[0]->insert_at(0, loop.boundaries);
    loop.n_atoms = int(scan.atoms.size());
  }
  auto *text = plan.known(scan.subject);
  loop.subject = text ? out.bytes(text->bytes, text->length) : values[scan.subject.id];
}

IR::Function *Lowering::replacement_body(IR::Module &m, const Replacement &sub) const {
  auto *matcher = compile_matcher(m, sub.pattern);
  auto name = "lua_proto_substitute_" + std::to_string(m.funcs.size());
  auto *f = function(m, name, {IR::ptr_ty, Ty::I64, Ty::I64, IR::ptr_ty, IR::ptr_ty});
  f->ret_ty = Ty::I64;
  Emitter code(m, f);
  auto *source = code.args[0];
  auto *limit = code.args[1];
  auto *dest = code.args[3];
  auto zero = code.b().constant(Ty::I64, 0);
  auto *bounds = code.b().make(Op::Alloca, IR::ptr_ty);
  bounds->imm = sub.pattern.atoms.size() * 8;
  bounds->set_align(8);
  BB *head = f->new_block(), *search = f->new_block(), *matched = f->new_block(), *done = f->new_block();
  code.b().branch(nullptr, head);
  code.here = head;
  Node *cursor = code.b().make(Op::Phi, Ty::I64, {zero}), *count = code.b().make(Op::Phi, Ty::I64, {zero}),
       *written = code.b().make(Op::Phi, Ty::I64, {zero});
  auto *more = code.b().cmp(Op::Slt, count, code.args[2]);
  if (sub.pattern.anchored) more = code.b().make(Op::And, Ty::I32, {more, code.b().cmp(Op::Eq, count, zero)});
  code.b().branch(more, search, done);
  code.here = search;
  auto *start = code.call(matcher, {source, limit, cursor, bounds});
  auto *found = code.b().cmp(Op::Ult, start, limit);
  code.b().branch(found, matched, done);
  code.here = matched;
  auto offset = [&](int j) {
    return j ? code.b().load(Ty::I64, Ty::I64, code.b().offset(bounds, 8 * (j - 1))) : start;
  };
  auto *last = offset(int(sub.pattern.atoms.size()));
  auto *append = helper(m, "flua_str_append");
  auto range = [&](Node *n, Node *begin, Node *end) {
    auto *bytes = code.b().make(Op::Add, IR::ptr_ty, {source, begin});
    auto *length = code.b().make(Op::Sub, Ty::I64, {end, begin});
    return code.call(append, {dest, n, bytes, length});
  };
  auto *n = range(written, cursor, start);
  for (const auto &part : sub.parts) {
    if (part.group < 0) {
      auto *literal = code.bytes(part.text.data(), part.text.size());
      n = code.call(append, {dest, n, literal, code.b().constant(Ty::I64, part.text.size())});
    } else if (!part.group) n = range(n, start, last);
    else {
      const auto &group = sub.pattern.groups[part.group - 1];
      if (group.position)
        n = code.call(helper(m, "flua_str_position"), {dest, n, code.b().offset(offset(group.first), 1)});
      else n = range(n, offset(group.first), offset(group.last));
    }
  }
  cursor->ops.push_back(last);
  written->ops.push_back(n);
  count->ops.push_back(code.b().offset(count, 1));
  code.b().branch(nullptr, head);
  code.here = done;
  code.b().store(Ty::I64, code.args[4], count);
  code.ret(range(written, cursor, limit));
  code.done();
  return f;
}

Node *Lowering::lower_replacement(Emitter &out, int index, Node *input, Node *size, Node *limit, bool only_size,
                                  Vec<Node *> &counts) const {
  auto *fn = replacement_body(out.m, plan.substitutions[index]);
  auto *count = out.f.new_inst(Op::Alloca, IR::ptr_ty);
  count->imm = 8;
  count->set_align(8);
  out.f.blocks[0]->insert_at(0, count);
  auto *nil = out.b().constant(IR::ptr_ty, 0);
  auto *n = out.call(fn, {input, size, limit, nil, count});
  counts[index] = out.b().load(Ty::I64, Ty::I64, count);
  if (only_size) return n;
  auto *result = out.call(helper(out.m, "flua_str_space"), {n});
  out.call(fn, {input, size, limit, result, count});
  return result;
}

Node *Lowering::scratch(Emitter &out, size_t slots) {
  auto *block = out.f.new_inst(Op::Alloca, IR::ptr_ty);
  block->imm = 8 * slots;
  block->set_align(8);
  out.f.blocks[0]->insert_at(0, block);
  return block;
}

Node *Lowering::locate(Emitter &out, int index, SearchResult &result, Node *subject, Node *n, Node *init, Node *needle,
                       Node *length) const {
  const auto &search = plan.searches[index];
  result.subject = subject;
  auto ir = out.b();
  auto *start = out.call(helper(out.m, "flua_str_start"), {init, n});
  auto *zero = ir.constant(Ty::I64, 0);
  if (needle) {
    auto *at = out.call(helper(out.m, "flua_str_find"), {subject, n, needle, length, start});
    result.success = ir.cmp(Op::Sge, at, zero);
    result.offsets = {at, ir.make(Op::Add, Ty::I64, {at, length})};
    return at;
  }
  int count = int(search.pattern.atoms.size());
  auto *bounds = scratch(out, count);
  for (int j = 0; j < count; j++)
    ir.store(Ty::I64, ir.offset(bounds, 8 * j), zero);
  auto *matcher = compile_matcher(out.m, search.pattern);
  auto *at = out.call(matcher, {subject, n, start, bounds});
  result.success = ir.cmp(Op::Ult, at, n);
  result.offsets.push_back(at);
  for (int j = 0; j < count; j++)
    result.offsets.push_back(ir.load(Ty::I64, Ty::I64, ir.offset(bounds, 8 * j)));
  return at;
}

Node *Lowering::position(Emitter &out, const SearchResult &result, int index, int slot) const {
  auto ir = out.b();
  int offset = slot < 0 ? 0 : plan.searches[index].pattern.groups[slot].first;
  auto *n = slot == -1 ? result.offsets.back() : ir.offset(result.offsets[offset], 1);
  auto *address = scratch(out, 1);
  ir.store(Ty::I64, address, n);
  return ir.select(result.success, address, ir.constant(IR::ptr_ty, 0));
}

Node *Lowering::borrowed_capture(Emitter &out, const SearchResult &match, const Borrow &view, bool size) const {
  const auto &group = plan.searches[view.query].pattern.groups[view.group];
  auto ir = out.b();
  Node *start = match.offsets[group.first];
  if (size) {
    auto *n = ir.make(Op::Sub, Ty::I64, {match.offsets[group.last], start});
    return ir.select(match.success, n, ir.constant(Ty::I64, -1));
  }
  auto *offset = ir.select(match.success, start, ir.constant(Ty::I64, 0));
  auto *ptr = ir.make(Op::Add, IR::ptr_ty, {match.subject, offset});
  return ir.select(match.success, ptr, ir.constant(IR::ptr_ty, 0));
}

Node *Lowering::lower_default_capture(Emitter &out, const Borrow &view, const Vec<Node *> &values, bool size) const {
  auto ir = out.b();
  Node *p = values[view.owner.id];
  auto *present = ir.cmp(Op::Ne, p, ir.constant(IR::ptr_ty, 0));
  auto *k = plan.known(view.fallback);
  if (size) return ir.select(present, values[plan.steps[view.owner.id].y.id], ir.constant(Ty::I64, k->length));
  return ir.select(present, p, out.bytes(k->bytes, k->length));
}

}
