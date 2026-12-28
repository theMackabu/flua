#include "flow/guards.h"

namespace Flua::AOT {

InputGuard::InputGuard(Emitter &out, const Vec<Input> &inputs, int pc) {
  signature = out.integer(0);
  Node *state = out.args[0];
  for (auto in : inputs)
    if (in.stored) {
      state = out.b().constant(IR::ptr_ty, 0);
      break;
    }
  for (auto in : inputs) {
    auto *slot = out.f.new_inst(Op::Alloca, IR::ptr_ty);
    slot->imm = in.key == sequence_key ? 16 : 8;
    slot->set_align(8);
    out.f.blocks[0]->insert_at(0, slot);
    slots.push_back(slot);
    auto *kind =
      out.call(helper(out.m, "flua_rt_input"), {state, out.args[1], out.integer(in.source), out.integer(in.key),
                                                out.integer(in.owner), out.integer(in.capture), slot});
    kinds.push_back(kind);
    signature = out.b().make(Op::Or, Ty::I32, {out.b().make(Op::Shl, Ty::I32, {signature, out.integer(2)}), kind});
  }
  if (!inputs.empty())
    if (auto *sample = IR::find_function(out.m, "flua_rt_sample"))
      out.call(sample, {out.args[1], out.integer(pc), out.integer(int(inputs.size())), signature});
}

Node *InputGuard::match(Emitter &out, unsigned floating, unsigned convertible) const {
  if (convertible) {
    auto ir = out.b();
    Node *all = out.integer(1);
    for (unsigned j = 0; j < slots.size(); j++) {
      unsigned bit = 1u << j;
      auto *ok = convertible & bit ? ir.cmp(Op::Ne, kinds[j], out.integer(0))
                                   : ir.cmp(Op::Eq, kinds[j], out.integer(floating & bit ? 2 : 1));
      all = ir.make(Op::And, Ty::I32, {all, ok});
    }
    return all;
  }
  int wanted = 0;
  for (unsigned j = 0; j < slots.size(); j++)
    wanted = 4 * wanted + ((floating >> j) & 1 ? 2 : 1);
  return out.b().cmp(Op::Eq, signature, out.integer(wanted));
}

Node *InputGuard::number(Emitter &out, unsigned j) const {
  auto ir = out.b();
  auto *bits = ir.load(Ty::I64, Ty::I64, slots[j]);
  auto *integer = ir.cmp(Op::Eq, kinds[j], out.integer(1));
  auto *converted = ir.make(Op::SIToF, Ty::F64, {bits});
  auto *original = ir.make(Op::Bitcast, Ty::F64, {bits});
  return ir.select(integer, converted, original);
}

}
