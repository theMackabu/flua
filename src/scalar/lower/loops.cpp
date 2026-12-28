#include "scalar/loops.h"

namespace Flua::AOT::Scalar {

Node *LoopIR::seek(Emitter &out, Node *from) {
  if (matcher) return out.call(matcher, {subject, limit, from, boundaries});
  return mask ? scan(out, from, 0) : from;
}

Node *LoopIR::boundary(Emitter &out, int index) {
  auto *v = out.b().load(Ty::I64, Ty::I64, out.b().offset(boundaries, 8 * (index - 1)));
  if (index == n_atoms) after_match = v;
  return v;
}

Node *LoopIR::scan(Emitter &out, Node *pos, int consume) {
  return out.call(helper(out.m, "flua_scan"), {subject, limit, mask, pos, out.integer(consume)});
}

Node *LoopIR::measure(Emitter &out, Node *pos) {
  if (!mask) {
    auto ir = out.b();
    auto *pair = out.call(helper(out.m, "flua_utf8_next"), {subject, limit, pos});
    codepoint = ir.make(Op::And, Ty::I64, {pair, ir.constant(Ty::I64, 0xffffffffLL)});
    auto *width = ir.make(Op::Shr, Ty::I64, {pair, ir.constant(Ty::I64, 32)});
    after_match = ir.make(Op::Add, Ty::I64, {pos, width});
    return width;
  }
  after_match = repeated ? scan(out, pos, 1) : out.b().offset(pos, 1);
  return out.b().make(Op::Sub, Ty::I64, {after_match, pos});
}

Node *LoopIR::begin(Emitter &out, const Loop &l, const Vec<Node *> &values, i64 stride) {
  auto ir = out.b();
  header = out.f.new_block();
  exit = out.f.new_block();
  limit = values[l.last.id];
  Node *first = values[l.first.id];
  if (dictionary) {
    auto *pos = out.call(helper(out.m, "flua_dict_next"), {dictionary, first});
    ir.branch(ir.cmp(Op::Ne, pos, ir.constant(Ty::I64, 0)), header, exit);
    out.here = header;
    return out.b().make(Op::Phi, Ty::I64, {pos});
  }
  if (l.lines) {
    reader = out.call(helper(out.m, "flua_lines_open"), {out.integer(l.keep_break)});
    auto *size = out.call(helper(out.m, "flua_lines_next"), {reader});
    ir.branch(ir.cmp(Op::Sge, size, ir.constant(Ty::I64, 0)), header, exit);
    out.here = header;
    return out.b().make(Op::Phi, Ty::I64, {size});
  }
  if (subject) {
    first = seek(out, first);
    ir.branch(ir.cmp(Op::Ult, first, limit), header, exit);
    out.here = header;
    return out.b().make(Op::Phi, Ty::I64, {first});
  }
  if (l.may_skip) {
    Node *valid = nullptr;
    if (l.last.tag == Float) limit = Arithmetic::forlimit(out, limit, out.integer(stride > 0), valid);
    auto *enters = ir.cmp(stride > 0 ? Op::Sle : Op::Sge, values[l.first.id], limit);
    if (valid) enters = ir.make(Op::And, Ty::I32, {enters, valid});
    ir.branch(enters, header, exit);
  } else ir.branch(nullptr, header);
  out.here = header;
  return out.b().make(Op::Phi, Ty::I64, {values[l.first.id]});
}

void LoopIR::finish(Emitter &out, const Loop &l, const Vec<Node *> &values, i64 stride) {
  auto ir = out.b();
  for (int j = 0; j < l.base; j++)
    if (l.header[j].number() && l.header[j].id != l.before[j].id)
      values[l.header[j].id]->ops.push_back(values[l.back[j].id]);
  for (const auto &carry : l.producer_carries)
    values[carry.first.id]->ops.push_back(values[carry.second.id]);
  for (const auto &field : l.fields)
    values[field.header.id]->ops.push_back(values[field.back.id]);
  Node *index = values[l.index], *step = values[l.stride.id];
  if (dictionary) {
    auto *pos = out.call(helper(out.m, "flua_dict_next"), {dictionary, index});
    index->ops.push_back(pos);
    ir.branch(ir.cmp(Op::Ne, pos, ir.constant(Ty::I64, 0)), header, exit);
    out.here = exit;
    return;
  }
  if (reader) {
    auto *size = out.call(helper(out.m, "flua_lines_next"), {reader});
    index->ops.push_back(size);
    ir.branch(ir.cmp(Op::Sge, size, ir.constant(Ty::I64, 0)), header, exit);
    out.here = exit;
    return;
  }
  if (subject) {
    auto *again = seek(out, after_match);
    index->ops.push_back(again);
    ir.branch(ir.cmp(Op::Ult, again, limit), header, exit);
    out.here = exit;
    return;
  }
  Node *distance = ir.make(Op::Sub, Ty::I64, {stride > 0 ? limit : index, stride > 0 ? index : limit});
  Node *magnitude = stride > 0 ? step : ir.make(Op::Neg, Ty::I64, {step});
  Node *more = ir.cmp(Op::Uge, distance, magnitude);
  index->ops.push_back(ir.make(Op::Add, Ty::I64, {index, step}));
  ir.branch(more, header, exit);
  out.here = exit;
}

}
