#include "flow/callsites.h"
#include "support/common.h"

namespace Flua::AOT {

unsigned CallSites::loop_signature(const BCProto &p) {
  if (p.params < 4 || p.params > 6) return 0;
  Vec<unsigned> origin(256, 0);
  for (int j = 0; j < p.params; ++j)
    origin[j] = 1u << j;
  unsigned controls = 0;
  for (int pc = 0; pc < p.count; ++pc) {
    const auto &i = p.ops[pc];
    StringView op = i.name;
    if (op == "FORPREP" && i.a + 2 < p.stack) controls |= origin[i.a] | origin[i.a + 1] | origin[i.a + 2];
    unsigned from = (op == "MOVE" || op == "ADDI") ? origin[i.b] : 0;
    int end = bc_write_end(&p, &i);
    for (int j = i.a; j < end; ++j)
      origin[j] = j == i.a ? from : 0;
  }
  return controls ? ((1u << p.params) - 1) & ~controls : 0;
}

void CallSites::record(const BCProgram &bc, const BCIns &call, const Vec<int> &r) {
  int target = r[call.a];
  if (target < 0 || target >= bc.count) return;
  int n = bc.protos[target].params;
  if (n < 4 || n > 6 || call.b != n + 1 || call.a + n >= int(r.size())) return;
  unsigned fp = 0, missing = 0;
  int known = 0;
  for (int j = 0; j < n; j++) {
    int type = r[call.a + 1 + j];
    if (type == number) fp |= 1u << j;
    if (type == number || type == integer) ++known;
    else missing |= 1u << j;
  }
  if (known < n - 1) return;
  auto &selected = masks[target];
  for (unsigned mask : {fp, fp | missing}) {
    if (!mask || mask == (1u << n) - 1 || selected.size() >= 3) continue;
    if (!contains(selected, mask)) selected.push_back(mask);
  }
}

CallSites::CallSites(const BCProgram &bc) : masks(bc.count) {
  for (int index = 0; index < bc.count; index++) {
    const auto &p = bc.protos[index];
    Vec<int> r(256, unknown);
    for (int pc = 0; pc < p.count; pc++) {
      const auto &i = p.ops[pc];
      StringView op = i.name;
      int a = i.a;
      if (op == "CLOSURE") r[a] = bc_child(&bc, index, i.bx);
      else if (op == "MOVE") r[a] = r[i.b];
      else if (op == "LOADI") r[a] = integer;
      else if (op == "LOADF") r[a] = number;
      else if (op == "GETTABUP" && i.b == p.env) {
        auto k = bc_constant(&p, i.c);
        StringView key = k.type == BC_STRING ? StringView(k.bytes, k.length) : StringView{};
        r[a] = key == "tonumber" ? convert : key == "math" ? math_table : unknown;
      } else if (op == "GETFIELD" && r[i.b] == math_table) {
        auto k = bc_constant(&p, i.c);
        r[a] = k.type == BC_STRING && StringView(k.bytes, k.length) == "tointeger" ? to_int : unknown;
      } else if (op == "LOADK") {
        auto k = bc_constant(&p, i.bx);
        auto tag = k.type;
        if (tag == BC_STRING && k.length <= 128 && a > 0 && r[a - 1] == convert)
          tag = bc_number_string(k.bytes, k.length, 0, 0).type;
        r[a] = tag == BC_INT ? integer : tag == BC_FLOAT ? number : unknown;
      } else if (op == "CALL" || op == "TAILCALL") {
        record(bc, i, r);
        int predicted = unknown;
        if (i.b == 2 && i.c == 2 && a + 1 < p.stack) {
          if (r[a] == to_int) predicted = integer;
          if (r[a] == convert && (r[a + 1] == number || r[a + 1] == integer)) predicted = r[a + 1];
        }
        for (int j = a; j < p.stack; j++)
          r[j] = unknown;
        r[a] = predicted;
      } else if (op == "LOADNIL") {
        for (int j = a; j <= a + i.b && j < 256; j++)
          r[j] = unknown;
      } else if (op == "SELF") {
        r[a] = unknown;
        if (a < 255) r[a + 1] = unknown;
      } else if (op == "JMP" || op == "EXTRAARG" || op == "CLOSE" || op.starts_with("MMBIN") || op.starts_with("SET") ||
                 op == "TEST" || op.starts_with("EQ") || op.starts_with("LT") || op.starts_with("LE") || op == "GTI" ||
                 op == "GEI")
        continue;
      else r[a] = unknown;
    }
  }
}

}
