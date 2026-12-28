#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::numeric_region(const BCProto &p, int &pc, Vec<Value> &regs) {
  int end = p.ops[pc].loop_end;
  if (p.count > 16384 || end <= pc + 1 || end >= p.count || end - pc > 256) return false;
  int active = bc_locals(&p, pc);
  if (!active || active > p.stack) return false;
  Backedge loop;
  auto &flow = loop.graph;
  flow.entry = pc;
  flow.exit = end;
  Vec<Ty> types;
  Vec<u8> written(active, 0);
  for (int at = pc; at < end; at++) {
    const auto &i = p.ops[at];
    StringView op = i.name;
    if (op == "GETUPVAL" || op == "GETTABUP" || op == "CALL" || op == "TAILCALL") return false;
    if (op == "CLOSE") continue;
    if (op == "JMP" || op.starts_with("MMBIN") || op == "TEST" || op == "LT" || op == "LE" || op == "EQ" ||
        op == "LTI" || op == "LEI" || op == "GTI" || op == "GEI" || op == "EQI" || op == "EQK")
      continue;
    if ((op == "FORPREP" || op == "FORLOOP") && i.a < active) return false;
    if (i.a < active) {
      if (!regs[i.a].number() || op == "LOADNIL") return false;
      written[i.a] = 1;
    }
  }
  for (int i = 0; i < active; ++i) {
    if (!regs[i].number()) continue;
    flow.sources.push_back({i, -1});
    types.push_back(native_ty(regs[i]));
    loop.inputs.push_back(regs[i]);
    if (written[i]) flow.outputs.push_back(i);
  }
  if (flow.outputs.empty() || !flow.analyze(p, types, false) || flow.cost > budget) return false;
  budget -= flow.cost;
  steps.push_back({BeginRegion, {Unknown, int(backedges_ir.size())}});
  for (int reg : flow.outputs) {
    auto &value = flow.input[end][reg];
    regs[reg] = emit(RegionValue, {Unknown, reg}, {}, value.type() == Ty::I64 ? Int : Float);
  }
  for (int i = active; i < 256; i++)
    regs[i] = {};
  backedges_ir.push_back(std::move(loop));
  pc = end - 1;
  return true;
}

}
