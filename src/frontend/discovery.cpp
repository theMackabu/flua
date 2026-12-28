#include "frontend/discovery.h"

namespace Flua {

SourceScan::Origin SourceScan::global(BCConstant name) {
  if (name.type != BC_STRING) return {};
  StringView s(name.bytes, name.length);
  if (s == "require") return {Require};
  if (s == "load") return {Load};
  if (s == "loadfile") return {LoadFile};
  if (s == "dofile") return {DoFile};
  if (s == "pcall") return {PCall};
  if (s == "xpcall") return {XPCall};
  return {};
}

void SourceScan::call(const BCIns &i, const Vec<Origin> &slots) {
  int a = i.a, end = i.b ? a + i.b : int(slots.size());
  Kind f = slots[a].kind;
  bool optional = f == PCall || f == XPCall;
  int arg = a + (f == PCall ? 2 : f == XPCall ? 3 : 1);
  if (arg >= end || arg >= int(slots.size()) || slots[arg].kind != Text) return;
  if (optional) f = slots[a + 1].kind;
  if (f == Require || f == Load || f == LoadFile || f == DoFile)
    requests.push_back({f, slots[arg].text, i.line, optional});
}

void SourceScan::mark_jump(Vec<int> &join, int pc, const BCIns &i) {
  StringView op = i.name;
  int dst;
  if (op == "JMP") dst = pc + 1 + i.sj;
  else if (op == "FORPREP") dst = pc + 2 + i.bx;
  else if (op == "TFORPREP") dst = pc + 1 + i.bx;
  else if (op == "FORLOOP" || op == "TFORLOOP") dst = pc + 1 - i.bx;
  else if (op == "LFALSESKIP") dst = pc + 2;
  else return;
  if (dst >= 0 && dst < int(join.size())) join[dst] = 1;
}

void SourceScan::mark_mutable(const BCProgram &unit, Vec<Scope> &scopes, int n, int slot) {
  while (unit.protos[n].parent >= 0) {
    const auto &p = unit.protos[n];
    int captured = bc_capture(&p, slot);
    n = p.parent;
    if (captured >= 0) {
      scopes[n].escaped_writes[captured] = 1;
      break;
    }
    slot = ~captured;
  }
}

SourceScan::SourceScan(const BCProgram &unit) {
  Vec<Scope> scopes(unit.count);
  for (int n = 0; n < unit.count; n++) {
    const auto &p = unit.protos[n];
    auto &s = scopes[n];
    s.writes.resize(p.stack);
    s.escaped_writes.resize(p.stack);
    s.captures.resize(p.upvalues);
    for (int j = 0; j < p.params; j++)
      s.writes[j] = 1;
    for (int pc = 0; pc < p.count; pc++) {
      const auto &i = p.ops[pc];
      if (StringView(i.name) == "SETUPVAL") mark_mutable(unit, scopes, n, i.b);
      int end = bc_write_end(&p, &i);
      for (int j = i.a; j < end; j++)
        ++s.writes[j];
    }
  }
  for (int n = 0; n < unit.count; n++) {
    const auto &p = unit.protos[n];
    const auto &s = scopes[n];
    Vec<int> joins(p.count);
    Vec<Origin> slots(p.stack);
    for (int pc = 0; pc < p.count; pc++)
      mark_jump(joins, pc, p.ops[pc]);
    for (int pc = 0; pc < p.count; pc++) {
      if (joins[pc])
        for (int j = 0; j < p.stack; j++)
          if (s.writes[j] != 1) slots[j] = {};
      const auto &i = p.ops[pc];
      StringView op = i.name;
      Origin value;
      if (op == "GETTABUP" && i.b == p.env) value = global(bc_constant(&p, i.c));
      else if (op == "LOADK") {
        auto k = bc_constant(&p, i.bx);
        if (k.type == BC_STRING) value = {Text, StringView(k.bytes, k.length)};
      } else if (op == "MOVE") value = slots[i.b];
      else if (op == "GETUPVAL") value = s.captures[i.b];
      else if (op == "CALL" || op == "TAILCALL") call(i, slots);
      else if (op == "CLOSURE") {
        int child = bc_child(&unit, n, i.bx);
        if (child < 0) continue;
        const auto &f = unit.protos[child];
        auto &up = scopes[child].captures;
        for (int j = 0; j < f.upvalues; ++j) {
          int slot = bc_capture(&f, j);
          if (slot < 0) up[j] = s.captures[~slot];
          else if (s.writes[slot] == 1) up[j] = slots[slot];
        }
      }
      int end = bc_write_end(&p, &i);
      for (int j = i.a; j < end; j++)
        slots[j] = j == i.a && !s.escaped_writes[j] ? value : Origin{};
    }
  }
}

}
