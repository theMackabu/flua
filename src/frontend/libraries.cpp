#include "frontend/libraries.h"

namespace Flua {

bool Libraries::can_remove_allocations() const {
  return !all && !observable_heap;
}

bool Libraries::enable(StringView kind, StringView name) {
  String flag = "#define FLUA_" + String(kind) + "_" + String(name) + " 1\n";
  if (defines.find(flag) != String::npos) return false;
  defines += flag;
  return true;
}

void Libraries::use_field(StringView key, bool global) {
  constexpr StringView fields[] = {
#include "library-fields.inc"
  };
  for (auto field : fields)
    if (key == field) {
      enable(global ? "GLOBAL" : "FIELD", field);
      return;
    }
}

bool Libraries::consumes_table(const BCProto &p, int pc) {
  if (pc + 1 >= p.count) return false;
  const auto &next = p.ops[pc + 1];
  int slot = p.ops[pc].a;
  return StringView(next.name) == "GETFIELD" && next.b == slot && next.a == slot;
}

bool Libraries::closed_load(const Bundle &bundle, const BCProto &p, int pc, StringView loader) {
  if (pc + 2 >= p.count) return false;
  int callee = p.ops[pc].a;
  const auto &key = p.ops[pc + 1];
  if (StringView(key.name) != "LOADK" || key.a != callee + 1) return false;
  auto arg = bc_constant(&p, key.bx);
  if (arg.type != BC_STRING) return false;
  String text(arg.bytes, arg.length);
  if (loader == "require") {
    if (!bundle.modules.count(text)) return false;
  } else if (loader == "load") {
    if (!bundle.literals.count(text)) return false;
  } else if (!bundle.files.count(text)) return false;
  for (int j = pc + 2; j < p.count; ++j) {
    const auto &i = p.ops[j];
    StringView op = i.name;
    if ((op == "CALL" || op == "TAILCALL") && i.a == callee) return i.b >= 2;
    if (i.a <= callee + 1 ||
        !(op == "MOVE" || op == "LOADK" || op == "LOADNIL" || op == "GETUPVAL" || op == "GETTABUP" ||
          op == "GETFIELD" || op == "NEWTABLE" || op == "SETFIELD" || op == "LOADI" || op == "LOADF"))
      return false;
    if ((op == "MOVE" || op == "GETFIELD") && i.b <= callee + 1 && i.b >= callee) return false;
    if (op == "SETFIELD" && !i.k && (i.c == callee || i.c == callee + 1)) return false;
    if (op == "NEWTABLE") {
      if (j + 1 >= p.count || StringView(p.ops[j + 1].name) != "EXTRAARG") return false;
      ++j;
    }
  }
  return false;
}

void Libraries::analyze(const Bundle &bundle) {
  const BCProgram &bc = bundle.image;
  constexpr StringView base[] = {"arg",    "_VERSION",     "print",        "type",     "tostring", "tonumber",
                                 "select", "error",        "assert",       "warn",     "pcall",    "xpcall",
                                 "next",   "pairs",        "ipairs",       "rawequal", "rawlen",   "rawget",
                                 "rawset", "setmetatable", "getmetatable", "string"};
  constexpr StringView optional[] = {"math", "table", "utf8", "coroutine", "io", "os"};
  bool complete = false;
  for (int j = 0; j < bc.count; j++) {
    const auto &p = bc.protos[j];
    for (int pc = 0; pc < p.count; pc++) {
      const auto &i = p.ops[pc];
      StringView op = i.name;
      if ((op == "GETUPVAL" || op == "SETUPVAL") && i.b == p.env) return;
      if (op == "SETTABUP" && i.a == p.env) return;
      if (op == "GETTABLE") enable("ALL", "string");
      if (op != "SELF" && op != "GETFIELD" && op != "GETTABUP") continue;
      auto k = bc_constant(&p, i.c);
      if (k.type != BC_STRING) return;
      StringView key(k.bytes, k.length);
      bool global = op == "GETTABUP" && i.b == p.env;
      use_field(key, global);
      if (!global) continue;
      if (key == "_G" || key == "debug" || key == "package") return;
      if (key == "load" || key == "loadfile" || key == "dofile" || key == "require") {
        if (!closed_load(bundle, p, pc, key)) return;
        if (key == "require" && enable("USE", "package")) names += ", package";
        continue;
      }
      if (key == "setmetatable" || key == "getmetatable") {
        observable_heap = true;
        enable("ALL", "string");
      }
      if (key == "io") observable_heap = true;
      bool known = false;
      for (auto name : base)
        if (key == name) known = true;
      if (key == "string" && !consumes_table(p, pc)) enable("ALL", "string");
      for (auto name : optional)
        if (key == name) {
          if (name == "coroutine") coroutines = true;
          known = true;
          if (enable("USE", name)) {
            names += ", ";
            names += name;
          }
          if (!consumes_table(p, pc)) enable("ALL", name);
        }
      if (!known) complete = true;
    }
  }
  loader = false;
  if (complete) return;
  all = false;
  defines += "#define FLUA_SELECT_LIBS 1\n";
}

}
