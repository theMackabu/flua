#pragma once

#include "aot/emitter.h"

namespace Flua::AOT {

struct Arithmetic {
  enum Kind {
    Invalid,
    Add,
    Sub,
    Mul,
    Neg,
    RealDiv,
    FloorDiv,
    Mod,
    Power,
    BitAnd,
    BitOr,
    BitXor,
    BitNot,
    Left,
    Right,
    Abs,
    Sqrt,
    Min,
    Max,
    Rem,
    Sin,
    Cos,
    Tan,
    Asin,
    Acos,
    Atan,
    Exp,
    Deg,
    Rad,
    Log,
    LogBase
  };
  static Kind builtin(StringView name);
  static Kind decode(StringView op);
  static Ty result(Kind k, Ty x, Ty y);
  static bool checked(Kind k, Ty type);
  static StringView library(Kind k, Ty type);
  static Node *real(IRBuilder ir, Node *n);
  static Op relation(StringView op);
  static Node *compare(Emitter &out, Op test, Node *x, Node *y);
  static Node *forlimit(Emitter &out, Node *v, Node *up, Node *&valid);
  static Node *shift(IRBuilder ir, Node *x, Node *y, bool left);
  static Node *lower(Emitter &out, Kind k, Node *x, Node *y);
};

}
