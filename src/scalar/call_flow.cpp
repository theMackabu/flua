#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::call_flow(int id, const Vec<Value> &regs, int first, int end, Vec<Value> &returns) {
  int index = closures[id].proto;
  const auto &p = program->protos[index];
  if (p.vararg || p.params + p.upvalues > 8 || p.params > end - first || p.count > 512) return false;
  bool complex = false, recursive = false;
  int exits = 0;
  for (int pc = 0; pc < p.count; pc++) {
    const auto &i = p.ops[pc];
    StringView op = i.name;
    if ((op == "JMP" && i.sj < 0) || op == "FORPREP" || op == "TAILCALL") complex = true;
    if (op == "RETURN1" || (op == "RETURN" && i.b == 2)) ++exits;
    if (op == "CALL") recursive = true;
    if (op == "CLOSURE" || op == "TBC" || op == "SETUPVAL") return false;
  }
  if (!complex && !recursive && exits <= 1) return false;
  FlowCall call{-1, {}};
  for (int j = 0; j < p.params; j++)
    call.args.push_back(regs[first + j]);
  int self = -1;
  for (int j = 0; j < p.upvalues; ++j) {
    Value v = bindings[closures[id].cells[j]].get();
    if (v.tag == Closure && v.id == id && self < 0) self = j;
    else call.args.push_back(v);
  }
  Vec<Ty> types;
  unsigned nz = 0;
  for (Value v : call.args) {
    if (!v.number()) return false;
    if (nonzero(v)) nz |= 1u << types.size();
    types.push_back(native_ty(v));
  }
  for (size_t j = 0; j < flows.size(); j++) {
    const auto &body = flows[j];
    if (body.proto == index && body.graph.self == self && body.types == types && !(body.graph.known_nonzero & ~nz)) {
      call.body = int(j);
      break;
    }
  }
  if (call.body < 0) {
    NumericFlow graph;
    graph.self = self;
    if (recursive) {
      if (!graph.analyze_recursion(p, types, self)) return false;
    } else if (!graph.analyze(p, types, false)) {
      if (!nz) return false;
      NumericFlow proven;
      proven.known_nonzero = nz;
      proven.self = self;
      if (!proven.analyze(p, types, false)) return false;
      graph = std::move(proven);
    }
    if (graph.cost > budget) return false;
    budget -= graph.cost;
    call.body = int(flows.size());
    flows.push_back({index, std::move(types), std::move(graph)});
  }
  const auto &selected = flows[call.body].graph;
  if (selected.recursive() && !limit_input(call.args[selected.rank], NumericFlow::max_rank)) return false;
  auto result = selected.result;
  returns.push_back(emit(InvokeFlow, {Unknown, int(flow_calls.size())}, {}, result == Ty::I64 ? Int : Float));
  flow_calls.push_back(std::move(call));
  return true;
}

}
