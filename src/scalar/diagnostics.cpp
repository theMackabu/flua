#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::decline(const char *reason) {
  stop_reason = reason;
  return false;
}

const char *Plan::call_reason(const Vec<Value> &r, int a, int end, bool restricted) const {
  auto fn = r[a];
  if (fn.tag >= DebugInfo && fn.tag <= DebugSetMeta)
    return "This debug operation needs live Lua frames or runtime metadata.";
  if (fn.tag == Load || fn.tag == LoadFile || fn.tag == DoFile || fn.tag == Dump)
    return bundle && bundle->reuse_dumps
             ? "The source, environment or dump identity is dynamic."
             : "A script is loaded at runtime. Use --bundle-loads for literal source or files.";
  if (fn.tag == Collect) {
    if (a + 1 < end && r[a + 1].tag == Bytes) {
      auto *s = known(r[a + 1]);
      StringView op(s->bytes, s->length);
      if (op == "count") return "The program observes the Lua heap size.";
      if (op == "step") return "The program observes a collector step.";
    }
    return "The collector operation depends on live heap state.";
  }
  if (fn.tag == Require) return "The module or its initialization is dynamic. Use --bundle for literal imports.";
  if (fn.tag == Write || fn.tag == Flush || fn.tag == FileWrite || fn.tag == FileFlush)
    return "The write may expose a file handle, a conversion or an I/O error.";
  if (fn.tag == CoYield || fn.tag == CoResume || fn.tag == Wrapper)
    return "The suspension point or resume schedule depends on runtime state.";
  if (fn.tag == Pure) return "The string operation or its result count depends on runtime data.";
  if (fn.tag == ToNumber || fn.tag == ToInteger)
    return "The numeric conversion needs an input type or range that was not proved.";
  if (fn.tag == Assert) return "The assertion may fail at runtime.";
  if (fn.tag == Raise) return "The error value, stack location or handler needs Lua.";
  if (fn.tag == SetMeta) return "The metatable change needs Lua object identity or a protected handler.";
  if (restricted) return "This call may change state across a loop or branch.";
  return "The callee, its effects or its result types could not be proved.";
}

const char *Plan::reason() const {
  if (exhausted()) return "The analysis budget was reached.";
  if (stop_reason) return stop_reason;
  if (!missing_global.empty()) return "The global binding or its behavior needs the Lua runtime.";
  if (!stopped) return "A native lifetime could not be proved.";
  StringView op = stopped->name;
  if (op == "GETUPVAL" || op == "SETUPVAL") return "The closure cell may be shared or changed at runtime.";
  if (op == "GETTABLE" || op == "GETFIELD" || op == "GETTABUP" || op == "GETI")
    return "The table key, value or lookup method needs runtime resolution.";
  if (op.starts_with("SET")) return "The write can change a table's shape or escape its current scope.";
  if (op.starts_with("TFOR")) return "The iterator, closing value or sequence is dynamic.";
  if (op.starts_with("FOR")) return "The loop bounds, stride or carried values do not have stable native types.";
  if (op == "IDIV" || op == "IDIVK" || op == "MOD" || op == "MODK")
    return "The numeric tags or a nonzero integer divisor could not be proved.";
  if (op == "CLOSE" || op == "TBC") return "The close handler may observe a live Lua frame.";
  if (op == "TEST" || op == "TESTSET" || op == "JMP") return "The reachable branches need different state or effects.";
  return "This operation needs Lua values or control flow that the direct path cannot represent.";
}

}
