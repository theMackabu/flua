#include "scalar/arrays.h"

namespace Flua::AOT::Scalar {

bool Buffer::dynamic() const {
  return bound.tag != Unknown;
}

int Buffer::width() const {
  return tag == Predicate ? 1 : 8;
}

Ty Buffer::memory() const {
  return tag == Predicate ? Ty::I8 : tag == Float ? Ty::F64 : Ty::I64;
}

Node *Buffer::extent(Emitter &out, const Vec<Node *> &values) const {
  auto ir = out.b();
  if (!dynamic()) return ir.constant(Ty::I64, length);
  auto *n = values[bound.id];
  if (bound.tag == Float) n = out.call(helper(out.m, "flua_forlimit"), {n, out.integer(1)});
  auto *zero = ir.constant(Ty::I64, 0);
  return ir.select(ir.cmp(Op::Sgt, n, zero), n, zero);
}

Node *Buffer::allocate(Emitter &out, const Vec<Node *> &values, Node *count) const {
  auto ir = out.b();
  Node *base;
  if (heap) base = out.call(helper(out.m, "flua_array_new"), {count, out.integer(width())});
  else {
    base = out.f.new_inst(Op::Alloca, IR::ptr_ty);
    base->imm = width() * length;
    base->set_align(width());
    out.f.blocks[0]->insert_at(0, base);
  }
  for (size_t j = 0; j < initial.size(); ++j) {
    auto *v = values[initial[j].id];
    ir.store(memory(), ir.offset(base, width() * j), v);
  }
  return base;
}

Node *Buffer::address(IRBuilder ir, Node *base, Node *index) const {
  auto *offset = ir.make(Op::Mul, Ty::I64, {ir.offset(index, -1), ir.constant(Ty::I64, width())});
  return ir.make(Op::Add, IR::ptr_ty, {base, offset});
}

DropSchedule::DropSchedule(const Vec<Step> &steps, const Vec<Buffer> &buffers, size_t dictionaries)
    : arrays(int(buffers.size())) {
  if (buffers.empty() && !dictionaries) return;
  Vec<int> last(buffers.size() + dictionaries, -1);
  int depth = 0, exit = int(steps.size());
  for (int j = int(steps.size()) - 1; j >= 0; j--) {
    const auto &step = steps[j];
    if ((step.action == EndLoop || step.action == Join) && ++depth == 1) exit = j + 1;
    if ((step.action == BeginLoop || step.action == Branch) && --depth == 0) exit = j;
    if (step.buffer >= 0 && buffers[step.buffer].heap && last[step.buffer] < 0)
      last[step.buffer] = depth ? exit : j + 1;
    if (step.destination >= 0 && buffers[step.destination].heap && last[step.destination] < 0)
      last[step.destination] = depth ? exit : j + 1;
    if (step.dictionary >= 0 && last[arrays + step.dictionary] < 0)
      last[arrays + step.dictionary] = depth ? exit : j + 1;
  }
  at.resize(steps.size() + 1, -1);
  next.resize(last.size(), -1);
  for (size_t j = 0; j < last.size(); j++)
    if (last[j] >= 0) {
      size_t pos = size_t(last[j]);
      while (pos < steps.size() && steps[pos].action == Merge)
        ++pos;
      next[j] = at[pos];
      at[pos] = int(j);
    }
}

void DropSchedule::release(Emitter &out, const Vec<Node *> &storage, size_t pos) const {
  if (at.empty()) return;
  for (int j = at[pos]; j >= 0; j = next[j])
    out.call(helper(out.m, j < arrays ? "flua_array_drop" : "flua_dict_drop"), {storage[j]});
}

}
