#include "aot/numeric.h"

namespace Flua::AOT {

int Numeric::emit(const String &op, int a, int b) {
  steps.push_back({op, a, b});
  return int(steps.size()) - 1;
}

bool Numeric::analyze(const BCProto &p) {
  if (p.params != 1 || p.vararg || p.count > 128) return false;
  int pc = 0;
  auto is = [&](int at, const char *op) { return at < p.count && String(p.ops[at].name) == op; };
  if ((is(0, "LTI") || is(0, "LEI")) && !p.ops[0].k && !p.ops[0].a && is(1, "JMP")) {
    if (p.ops[1].sj == 1 && is(2, "RETURN1") && !p.ops[2].a) pc = 3;
    else if (p.ops[1].sj == 2 && is(2, "LOADI") && is(3, "RETURN1") && p.ops[2].a == p.ops[3].a) {
      constant_base = true;
      base_value = p.ops[2].sbx;
      pc = 4;
    } else return false;
    limit = p.ops[0].b - 127 + int(is(0, "LEI"));
    if (limit < 0) return false;
    early = true;
  }
  constexpr int unknown = -1, closure = -2;
  Vec<int> reg(256, unknown);
  reg[0] = emit("ARG");
  for (; pc < p.count; pc++) {
    auto &i = p.ops[pc];
    String op = i.name;
    if (op == "MOVE") reg[i.a] = reg[i.b];
    else if (op == "GETUPVAL") {
      if (i.b >= p.upvalues || (self >= 0 && self != i.b)) return false;
      self = i.b;
      reg[i.a] = closure;
    } else if (op == "CALL") {
      if (!early || i.b != 2 || i.c != 2 || reg[i.a] != closure || i.a >= 255) return false;
      int input = reg[i.a + 1];
      if (input < 0 || steps[input].op != "ADDI" || steps[input].lhs != 0 || steps[input].rhs >= 0) return false;
      for (int j = i.a + 1; j < 256; j++)
        reg[j] = unknown;
      reg[i.a] = emit(op, input);
    } else if (op == "ADDI") {
      if (reg[i.b] < 0 || !is(pc + 1, "MMBINI")) return false;
      reg[i.a] = emit(op, reg[i.b], i.c - 127);
      ++pc;
    } else if (op == "ADD" || op == "SUB" || op == "MUL") {
      if (reg[i.b] < 0 || reg[i.c] < 0 || !is(pc + 1, "MMBIN")) return false;
      reg[i.a] = emit(op, reg[i.b], reg[i.c]);
      ++pc;
    } else if (op == "RETURN1") {
      result = reg[i.a];
      return result >= 0 && steps.size() > 1 && (pc + 1 == p.count || (pc + 2 == p.count && is(pc + 1, "RETURN0")));
    } else return false;
  }
  return false;
}

}
