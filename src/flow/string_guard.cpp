#include "flow/string_guard.h"

namespace Flua::AOT {

bool StringAccess::find(const BCProto &p, int pc, StringAccess &entry) {
  auto &i = p.ops[pc];
  bool self = StringView(i.name) == "SELF";
  if (!self && (StringView(i.name) != "GETTABUP" || i.b >= p.upvalues)) return false;
  auto key = bc_constant(&p, i.c);
  if (key.type != BC_STRING) return false;
  int library = -1, field = i.c, fetch = pc;
  if (!self && StringView(key.bytes, key.length) == "string") {
    if (pc + 1 >= p.count) return false;
    auto &read = p.ops[pc + 1];
    if (StringView(read.name) != "GETFIELD" || read.b != i.a) return false;
    key = bc_constant(&p, read.c);
    if (key.type != BC_STRING) return false;
    library = i.c;
    field = read.c;
    ++fetch;
  }
  StringView name(key.bytes, key.length);
  if (name != "byte" && name != "len") return false;
  entry = {self ? 256 : ~i.b, library, field, pc, fetch, name == "len"};
  return true;
}

Node *StringAccess::check(Emitter &out) const {
  return out.call(helper(out.m, "flua_rt_string_function"),
                  {out.args[0], out.args[1], out.integer(source), out.integer(table), out.integer(field),
                   out.integer(length), out.integer(owner)});
}

}
