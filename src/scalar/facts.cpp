#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Value::optional_text() const {
  return tag == OptionalSpan;
}

bool Value::optional() const {
  return tag == Argument || tag == OptionalInt || optional_text();
}

bool Value::text() const {
  return tag == Bytes || tag == TextPtr || tag == Owned || tag == Span;
}

bool Value::number() const {
  return tag == Int || tag == Float;
}

bool Value::scalar() const {
  return tag >= Int && tag <= Bool;
}

Value Plan::bytes(StringView s) {
  if (s.size() > 1048576 - string_bytes) return {};
  string_bytes += s.size();
  strings.emplace_back(s.begin(), s.end());
  strings.back().push_back(0);
  return literal({BC_STRING, 0, 0, strings.back().data(), s.size()});
}

Value Plan::boolean(bool b) {
  return literal({BC_BOOLEAN, b});
}

bool Plan::truth(Value v) const {
  return v.tag != Nil && (v.tag != Bool || known(v)->integer);
}

bool Plan::table_type(Tag tag) {
  return tag == Table || tag == Args || tag == Math || tag == IoLib || tag == Debug || tag == TableLib ||
         tag == StringLib || tag == Utf8Lib || tag == Coroutine;
}

const char *Plan::type_name(Tag tag) {
  if (table_type(tag)) return "table";
  switch (tag) {
  case Int:
  case Float:
    return "number";
  case Nil:
    return "nil";
  case Span:
  case Owned:
  case TextPtr:
  case Bytes:
    return "string";
  case Predicate:
  case Bool:
    return "boolean";
  case Thread:
    return "thread";
  case Stdout:
  case Stdin:
  case CellId:
    return "userdata";
  case Unknown:
  case OptionalInt:
  case OptionalSpan:
  case Env:
    return nullptr;
  default:
    return "function";
  }
}

bool Plan::append(String &text, Value v, bool tostring) {
  auto *k = known(v);
  if (!k) return false;
  if (v.tag == Bytes) {
    if (k->length > 1048576 - text.size()) return false;
    text.append(k->bytes, k->length);
  } else if (v.number()) {
    char buf[64];
    int n = bc_format(k, buf);
    text.append(buf, n);
  } else if (tostring) text += v.tag == Nil ? "nil" : k->integer ? "true" : "false";
  else return false;
  return text.size() <= 1048576;
}

bool Plan::builtin(Value obj, Value key, Value &result) {
  const auto *k = known(key);
  if (!k || key.tag != Bytes) return false;
  StringView name(k->bytes, k->length);
  if (obj.tag == Env) {
    if (name == "require") result = {Require};
    else if (name == "load") result = {Load};
    else if (name == "loadfile") result = {LoadFile};
    else if (name == "dofile") result = {DoFile};
    else if (name == "select") result = {Select};
    else if (name == "collectgarbage") result = {Collect};
    else if (name == "pcall") result = {Protected};
    else if (name == "xpcall") result = {ExtendedProtected};
    else if (name == "error") result = {Raise};
    else if (name == "assert") result = {Assert};
    else if (name == "setmetatable") result = {SetMeta};
    else if (name == "getmetatable") result = {GetMeta};
    else if (name == "rawget") result = {RawGet};
    else if (name == "rawset") result = {RawSet};
    else if (name == "rawlen") result = {RawLen};
    else if (name == "rawequal") result = {RawEqual};
    else if (name == "debug") result = {Debug};
    else if (name == "io") result = {IoLib};
    else if (name == "_VERSION") result = bytes("Lua 5.5");
    else if (name == "table") result = {TableLib};
    else if (name == "string") result = {StringLib};
    else if (name == "utf8") result = {Utf8Lib};
    else if (name == "coroutine") result = {Coroutine};
    else if (name == "arg") result = {Args};
    else if (name == "pairs") result = {Pairs};
    else if (name == "next") result = {Next};
    else if (name == "ipairs") result = {IPairs};
    else if (name == "print") result = {Print};
    else if (name == "type") result = {TypeOf};
    else if (name == "tonumber") result = {ToNumber};
    else if (name == "tostring") result = {ToString};
    else if (name == "math") result = {Math};
    else {
      if (name.size() <= 64 &&
          name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") == StringView::npos)
        missing_global = String(name);
      return false;
    }
  } else if (obj.tag == IoLib) {
    if (name == "write") result = {Write};
    else if (name == "flush") result = {Flush};
    else if (name == "stdout") result = {Stdout};
    else if (name == "stdin") result = {Stdin};
    else if (name == "lines") result = {Lines};
    else return false;
  } else if (obj.tag == Stdin) {
    if (name != "lines") return false;
    result = {FileLines};
  } else if (obj.tag == Stdout) {
    if (name == "write") result = {FileWrite};
    else if (name == "flush") result = {FileFlush};
    else return false;
  } else if (obj.tag == Debug) {
    if (name == "getinfo") result = {DebugInfo};
    else if (name == "getlocal") result = {DebugLocal};
    else if (name == "setlocal") result = {DebugSetLocal};
    else if (name == "getupvalue") result = {DebugUp};
    else if (name == "setupvalue") result = {DebugSetUp};
    else if (name == "upvalueid") result = {DebugId};
    else if (name == "upvaluejoin") result = {DebugJoin};
    else if (name == "gethook") result = {DebugHook};
    else if (name == "getmetatable") result = {DebugGetMeta};
    else if (name == "setmetatable") result = {DebugSetMeta};
    else return false;
  } else if (obj.tag == TableLib) {
    if (name == "concat") result = {Concat};
    else if (name == "pack") result = {Pack};
    else if (name == "unpack") result = {Unpack};
    else if (name == "move") result = {Move};
    else if (name == "create") result = {Create};
    else if (name == "insert") result = {Insert};
    else if (name == "remove") result = {Remove};
    else if (name == "sort") result = {Sort};
    else return false;
  } else if (obj.tag == StringLib || obj.tag == Utf8Lib || obj.text()) {
    if (obj.tag != Utf8Lib && (name == "match" || name == "find")) {
      result = {name == "find" ? Find : Match};
      return true;
    }
    if (obj.tag != Utf8Lib && name == "gsub") {
      result = {GSub};
      return true;
    }
    if (obj.tag != Utf8Lib && name == "gmatch") {
      result = {GMatch};
      return true;
    }
    if (obj.tag == Utf8Lib && name == "codes") {
      result = {Utf8Codes};
      return true;
    }
    if (obj.tag != Utf8Lib && name == "dump") {
      result = {Dump};
      return true;
    }
    int id = bc_pure_id(obj.tag == Utf8Lib, k->bytes, k->length);
    if (id < 0) return false;
    result = {Pure, id};
  } else if (obj.tag == Coroutine) {
    if (name == "create") result = {CoCreate};
    else if (name == "resume") result = {CoResume};
    else if (name == "yield") result = {CoYield};
    else if (name == "wrap") result = {CoWrap};
    else if (name == "running") result = {CoRunning};
    else if (name == "isyieldable") result = {CoYieldable};
    else if (name == "close") result = {CoClose};
    else if (name == "status") result = {CoStatus};
    else return false;
  } else if (obj.tag == Math) {
    if (Arithmetic::builtin(name) >= Arithmetic::Rem) result = {MathCall, int(Arithmetic::builtin(name))};
    else if (name == "min") result = {Minimum};
    else if (name == "max") result = {Maximum};
    else if (name == "type") result = {MathType};
    else if (name == "tointeger") result = {ToInteger};
    else if (name == "maxinteger") result = integer(0x7fffffffffffffffLL);
    else if (name == "mininteger") result = integer(-0x7fffffffffffffffLL - 1);
    else if (name == "pi") result = literal({BC_FLOAT, 0, 3.14159265358979323846});
    else if (name == "abs") result = {Absolute};
    else if (name == "sqrt") result = {Sqrt};
    else if (name == "floor") result = {Floor};
    else if (name == "ceil") result = {Ceil};
    else return false;
  } else return false;
  return true;
}

bool Plan::pure_call(Tag fn, Value x, Value &result) {
  if (x.optional_text()) {
    if (fn == ToInteger) return parse_number(x, true, result);
    if (fn == TypeOf) result = emit(ArgType, x, {}, TextPtr);
    else if (fn == ToString) {
      auto fallback = bytes("nil");
      if (fallback.tag == Unknown) return false;
      result = default_capture(x, fallback);
    } else if (fn == MathType) result = literal({BC_NIL});
    else return false;
    return true;
  }
  if (x.tag == OptionalInt) {
    if (fn == TypeOf) result = emit(DictionaryType, x, {}, TextPtr);
    else if (fn == MathType) result = emit(DictionaryMathType, x, {}, Argument);
    else if (fn == ToInteger || fn == ToNumber) result = x;
    else return false;
    return true;
  }
  if (fn == ToNumber || fn == ToInteger) return parse_number(x, fn == ToInteger, result);
  if (fn == TypeOf) {
    if (x.tag == Argument) {
      result = emit(ArgType, x, {}, TextPtr);
      return true;
    }
    auto *name = type_name(x.tag);
    if (!name) return false;
    result = bytes(name);
  } else if (fn == MathType) {
    if (x.tag == Unknown) return false;
    result = x.number() ? bytes(x.tag == Int ? "integer" : "float") : literal({BC_NIL});
  } else if (fn == ToString) {
    if (x.tag == Predicate) {
      result = emit(BooleanText, x, {}, TextPtr);
      return true;
    }
    if (x.text()) {
      result = x;
      return true;
    }
    if (x.number() && !known(x)) return as_text(x, result);
    if (x.tag == Argument) {
      Value missing = bytes("nil");
      if (missing.tag != Bytes) return false;
      result = emit(DefaultText, x, missing, TextPtr);
      return true;
    }
    String text;
    if (!append(text, x, true)) return false;
    result = bytes(text);
  } else {
    if (!x.number()) return false;
    if (!known(x)) {
      if (fn == Sqrt || fn == Absolute) return calculate(fn == Sqrt ? Arithmetic::Sqrt : Arithmetic::Abs, x, x, result);
      if ((fn == Floor || fn == Ceil) && x.tag == Int) {
        result = x;
        return true;
      }
      return false;
    }
    const char *name = fn == Absolute ? "abs"
                       : fn == Ceil   ? "ceil"
                       : fn == Floor  ? "floor"
                       : fn == Sqrt   ? "sqrt"
                                      : nullptr;
    if (!name) return false;
    auto k = bc_math(name, known(x));
    if (k.type == BC_INVALID && fn == Sqrt) return calculate(Arithmetic::Sqrt, x, x, result);
    result = literal(k);
  }
  return result.tag != Unknown;
}

bool Plan::comparison(StringView op, Value x, Value y, bool &cond) const {
  if (ambiguous_identity(x, y)) return false;
  if (x.tag == Predicate || y.tag == Predicate) return false;
  if (x.tag == Unknown || y.tag == Unknown || x.tag == Record || y.tag == Record) return false;
  bool eq = op.starts_with("EQ");
  if (eq && ((x.tag == Nil && y.text()) || (y.tag == Nil && x.text()))) {
    cond = false;
    return true;
  }
  if (x.optional() || y.optional() || x.tag == TextPtr || y.tag == TextPtr || x.tag == Owned || y.tag == Owned ||
      x.tag == Span || y.tag == Span)
    return false;
  int cmp;
  if (x.number() && y.number()) {
    if (!known(x) || !known(y)) return false;
    cmp = bc_compare(known(x), known(y));
    if (cmp == 2) {
      cond = false;
      return true;
    }
  } else if (x.tag == Bytes && y.tag == Bytes) {
    auto *a = known(x);
    auto *b = known(y);
    cmp = StringView(a->bytes, a->length).compare(StringView(b->bytes, b->length));
  } else if (eq) {
    if (x.tag != y.tag) cond = false;
    else if (x.tag == Bool) cond = truth(x) == truth(y);
    else if (x.tag == Table || x.tag == Closure || x.tag == Thread || x.tag == Wrapper || x.tag == Pure ||
             x.tag == MathCall || x.tag == CellId || x.tag == Scanner)
      cond = x.id == y.id;
    else cond = true;
    return true;
  } else return false;
  cond = eq                     ? cmp == 0
         : op.starts_with("LT") ? cmp < 0
         : op.starts_with("LE") ? cmp <= 0
         : op == "GTI"          ? cmp > 0
                                : cmp >= 0;
  return true;
}

Ty Plan::native_ty(Value v) {
  return v.tag == Int ? Ty::I64 : v.tag == Float ? Ty::F64 : Ty::None;
}

bool Plan::nonzero(Value x) const {
  if (!x.number()) return false;
  if (const auto *v = known(x)) return x.tag == Int ? v->integer != 0 : v->number != 0;
  return steps[x.id].nonzero;
}

bool Plan::calculate(Arithmetic::Kind k, Value x, Value y, Value &result) {
  Ty ty = Arithmetic::result(k, native_ty(x), native_ty(y));
  if (ty == Ty::None) return false;
  if (Arithmetic::checked(k, ty) && !nonzero(y)) return false;
  bool nz = (k == Arithmetic::BitOr && (nonzero(x) || nonzero(y))) ||
            ((k == Arithmetic::Neg || k == Arithmetic::Abs) && nonzero(x));
  result = emit(Calculate, x, y, ty == Ty::I64 ? Int : Float);
  steps.back().calc = k;
  steps.back().nonzero = nz;
  return true;
}

bool Plan::arithmetic(const BCIns &i, Value x, Value y, Value &result) {
  StringView op = i.name;
  if ((x.tag == Bytes || y.tag == Bytes) && !op.starts_with("B") && !op.starts_with("SH")) {
    if (!parse_number(x, false, x) || !parse_number(y, false, y)) return false;
  }
  if (!x.number() || !y.number()) return false;
  if (known(x) && known(y)) {
    BCConstant folded = bc_fold(i.word, known(x), known(y));
    if (folded.type != BC_INVALID) {
      result = literal(folded);
      return true;
    }
  }
  return calculate(Arithmetic::decode(op), x, y, result);
}

bool Plan::fold_builtin(int id, const Vec<Value> &regs, int first, int end, Vec<Value> &results) {
  if (++pure_calls > 512 || end - first > 255) return false;
  Vec<BCConstant> args;
  for (int i = first; i < end; i++) {
    auto *k = known(regs[i]);
    if (!k) return false;
    if (k->length > 4194304 - folded_input) return false;
    folded_input += k->length;
    args.push_back(*k);
  }
  Vec<BCConstant> values(255);
  int n = bc_pure(id, args.data(), int(args.size()), values.data(), int(values.size()));
  if (n < 0) return false;
  bool ok = true;
  for (int j = 0; j < n; j++) {
    auto k = values[j];
    Value v = k.type == BC_STRING ? bytes(StringView(k.bytes, k.length)) : literal(k);
    if (v.tag == Unknown) ok = false;
    results.push_back(v);
    if (k.bytes) std::free(const_cast<char *>(k.bytes));
  }
  return ok;
}

}
