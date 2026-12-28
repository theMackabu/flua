#include "flow/graph.h"

namespace Flua::AOT {

bool NumericFlow::recursive() const {
  return rank >= 0;
}

int NumericFlow::decreasing_parameter(const BCProto &p) {
  if (p.vararg || p.count < 5 || p.count > 160 || p.stack > 32 || !p.params) return -1;
  const auto &guard = p.ops[0];
  StringView comparison = guard.name;
  bool below = !guard.k && (comparison == "LTI" || comparison == "LEI");
  bool above = guard.k && (comparison == "GTI" || comparison == "GEI");
  if ((!below && !above) || guard.a >= p.params || StringView(p.ops[1].name) != "JMP") return -1;
  int limit = guard.b - 127 + int(comparison == "LEI" || comparison == "GTI");
  if (limit < 0) return -1;
  int body = 2 + p.ops[1].sj;
  if (body <= 2 || body >= p.count) return -1;
  for (int j = 2; j < body; ++j) {
    const auto &i = p.ops[j];
    StringView op = i.name;
    if (op == "RETURN1" || (op == "RETURN" && i.b == 2)) return guard.a;
    if (op != "MOVE" && op != "LOADI" && op != "LOADK" && op != "LOADF" && op != "GETUPVAL" &&
        !op.starts_with("MMBIN") && Arithmetic::decode(op) == Arithmetic::Invalid)
      return -1;
  }
  return -1;
}

bool NumericFlow::analyze_recursion(const BCProto &p, const Vec<Ty> &types, int capture) {
  int parameter = decreasing_parameter(p);
  if (capture < 0 || parameter < 0 || parameter >= int(types.size()) || types[parameter] != Ty::I64) return false;
  for (Ty guess : {Ty::I64, Ty::F64}) {
    NumericFlow candidate;
    candidate.rank = parameter;
    candidate.self = capture;
    candidate.result = guess;
    if (candidate.analyze(p, types, false)) {
      *this = std::move(candidate);
      return true;
    }
  }
  return false;
}

bool NumericFlow::recur(const BCIns &i, State &r, bool tail) {
  int a = i.a;
  if (r[a].kind != Function || r[a].source != ~self || i.b != proto->params + 1 || a + i.b > proto->stack ||
      (tail ? i.k : i.c != 2) || r[a + 1 + rank].progress != Decreased)
    return false;
  Vec<Node *> values;
  for (int j = 0; j < proto->params; ++j) {
    Value v = r[a + 1 + j];
    if (v.kind != args[j].kind) return false;
    if (out) values.push_back(v.node);
  }
  if (out)
    for (size_t j = proto->params; j < args.size(); ++j)
      values.push_back(args[j].node);
  Node *n = out ? out->call_range(&out->f, values) : nullptr;
  for (int j = a + 1; j < proto->stack; ++j)
    r[j] = {};
  r[a] = {result == Ty::I64 ? Integer : Number, n};
  useful = true;
  return true;
}

}
