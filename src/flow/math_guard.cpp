#include "flow/math_guard.h"

namespace Flua::AOT {

bool MathAccess::find(const BCProto &p, int pc, MathAccess &result) {
  auto &i = p.ops[pc];
  if (StringView(i.name) != "GETTABUP") return false;
  auto key = bc_constant(&p, i.c);
  if (key.type != BC_STRING || i.b >= p.upvalues) return false;
  int table = -1, field = i.c, at = pc;
  if (StringView(key.bytes, key.length) == "math") {
    if (pc + 1 >= p.count) return false;
    auto &read = p.ops[pc + 1];
    if (StringView(read.name) != "GETFIELD" || read.b != i.a) return false;
    key = bc_constant(&p, read.c);
    if (key.type != BC_STRING) return false;
    table = i.c;
    field = read.c;
    ++at;
  }
  String name(key.bytes, key.length);
  auto fn = Arithmetic::builtin(name);
  if (fn == Arithmetic::Invalid) return false;
  result = {~i.b, table, field, pc, at, fn, std::move(name)};
  return true;
}

Node *MathAccess::check(Emitter &out) const {
  return out.call(helper(out.m, "flua_rt_math"), {out.args[1], out.integer(source), out.integer(table),
                                                  out.integer(field), out.bytes(name.data(), name.size())});
}

}
