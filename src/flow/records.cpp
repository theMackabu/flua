#include "flow/records.h"
#include "aot/arithmetic.h"

namespace Flua::AOT {

int RecordLayout::slots() const {
  return int(sites.size() * keys.size());
}

bool record_body(const BCProto &p) {
  if (p.vararg || p.upvalues || p.params > 6 || p.count > 128) return false;
  bool record = false;
  for (int pc = 0; pc < p.count; pc++) {
    auto &i = p.ops[pc];
    StringView op = i.name;
    if (op == "NEWTABLE") {
      record = true;
      continue;
    }
    if (op == "EXTRAARG" || op == "MOVE" || op == "LOADI" || op == "LOADF" || op == "SETLIST" || op == "GETI" ||
        op == "GETFIELD" || op == "GETTABLE" || op == "LEN" || op == "RETURN1" || op == "RETURN" || op == "RETURN0" ||
        op.starts_with("MMBIN") || Arithmetic::decode(op) != Arithmetic::Invalid)
      continue;
    if (op == "SETI" || op == "SETFIELD" || op == "SETTABLE" || op == "LOADK") {
      if (op != "LOADK" && !i.k) continue;
      auto type = bc_constant(&p, op == "LOADK" ? i.bx : i.c).type;
      if (type == BC_INT || type == BC_FLOAT) continue;
    }
    return false;
  }
  return record;
}

void RecordLayout::use(int key) {
  if (!contains(keys, key)) keys.push_back(key);
}

bool RecordLayout::prepare(const BCProto &p, int first, int end) {
  for (int pc = first; pc < end; pc++) {
    const auto &i = p.ops[pc];
    StringView op = i.name;
    if (op == "NEWTABLE") sites.push_back(pc);
    else if (op == "GETI") use(-2 - i.c);
    else if (op == "SETI") use(-2 - i.b);
    else if (op == "GETFIELD") use(i.c);
    else if (op == "SETFIELD") use(i.b);
    else if (op == "SETLIST") {
      if (i.k || !i.vb || i.vb > 32) return false;
      for (int j = 1; j <= i.vb; j++)
        use(-2 - i.vc - j);
    }
    if (keys.size() > 32 || sites.size() > 8) return false;
  }
  return slots() <= 96;
}

int RecordLayout::base(int pc, int stack) const {
  for (size_t j = 0; j < sites.size(); j++)
    if (sites[j] == pc) return stack + int(j * keys.size());
  return -1;
}

int RecordLayout::offset(int base, int key) const {
  for (size_t j = 0; j < keys.size(); j++)
    if (keys[j] == key) return base + int(j);
  return -1;
}

}
