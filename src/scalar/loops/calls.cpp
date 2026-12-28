#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

SaveLoop::SaveLoop(int &slot, int next) : slot(slot), saved(slot) {
  slot = next;
}

SaveLoop::~SaveLoop() {
  slot = saved;
}

bool Plan::external_object(int table) const {
  return isolated_loop >= 0 && table < loops[isolated_loop].local_base;
}

bool Plan::isolated_operation(Tag tag) const {
  if (isolated_loop < 0) return true;
  return tag == Closure || tag == Table || tag == RawGet || tag == RawSet || tag == GetMeta || tag == SetMeta ||
         tag == RawLen || tag == RawEqual || tag == Pure || tag == Select || tag == TypeOf || tag == ToNumber ||
         tag == ToInteger || tag == ToString || (tag >= Absolute && tag <= MathCall);
}

bool Plan::simple_helper(const BCProto &p) const {
  if (p.count > 256 || p.vararg) return false;
  for (int pc = 0; pc < p.count; ++pc) {
    const auto &i = p.ops[pc];
    StringView op = i.name;
    if (op == "TBC" || op == "CLOSE" || op == "CLOSURE" || op == "SETUPVAL" || op == "SETTABUP" ||
        op.starts_with("TFOR") || op.starts_with("FOR") || (op == "JMP" && i.sj < 0))
      return false;
  }
  return true;
}

bool Plan::loop_call(const Vec<Value> &r, int a, int end, Vec<Value> &results, int thread) {
  if (!bundle || current_loop < 0 || isolated_loop >= 0) return false;
  SaveLoop fence(isolated_loop, current_loop);
  if (!call(r, a, end, results, false, false, thread)) return false;
  ++proven_helpers;
  return true;
}

}
