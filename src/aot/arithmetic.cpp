#include "aot/arithmetic.h"

namespace Flua::AOT {

Arithmetic::Kind Arithmetic::builtin(StringView name) {
  constexpr StringView names[] = {"abs",  "sqrt", "min",  "max", "fmod", "sin", "cos", "tan",
                                  "asin", "acos", "atan", "exp", "deg",  "rad", "log"};
  for (unsigned j = 0; j < sizeof(names) / sizeof(names[0]); j++)
    if (names[j] == name) return Kind(Abs + j);
  return Invalid;
}

Arithmetic::Kind Arithmetic::decode(StringView op) {
  if (op == "UNM") return Neg;
  if (op == "BNOT") return BitNot;
  if (op.starts_with("ADD")) return Add;
  if (op.starts_with("SUB")) return Sub;
  if (op.starts_with("MUL")) return Mul;
  if (op.starts_with("DIV")) return RealDiv;
  if (op.starts_with("IDIV")) return FloorDiv;
  if (op.starts_with("MOD")) return Mod;
  if (op.starts_with("POW")) return Power;
  if (op.starts_with("BAND")) return BitAnd;
  if (op.starts_with("BOR")) return BitOr;
  if (op.starts_with("BXOR")) return BitXor;
  if (op.starts_with("SHL")) return Left;
  if (op.starts_with("SHR")) return Right;
  return Invalid;
}

Ty Arithmetic::result(Kind k, Ty x, Ty y) {
  if (k == Invalid || (x != Ty::I64 && x != Ty::F64) || (y != Ty::I64 && y != Ty::F64)) return Ty::None;
  if (k == RealDiv || k == Power || k == Sqrt || k >= Sin) return Ty::F64;
  if (k == Neg || k == Abs) return x;
  if (k >= BitAnd && k <= Right) return x == Ty::I64 && y == Ty::I64 ? Ty::I64 : Ty::None;
  if (k == Min || k == Max) return x == y ? x : Ty::None;
  return x == Ty::I64 && y == Ty::I64 ? Ty::I64 : Ty::F64;
}

bool Arithmetic::checked(Kind k, Ty type) {
  return (k == FloorDiv || k == Mod || k == Rem) && type == Ty::I64;
}

StringView Arithmetic::library(Kind k, Ty type) {
  if (k == Mod) return type == Ty::I64 ? "flua_int_mod" : "flua_float_mod";
  if (k == FloorDiv) return type == Ty::I64 ? "flua_int_div" : "flua_float_div";
  if (k == Power) return "flua_float_pow";
  if (k == Rem) return type == Ty::I64 ? "flua_math_irem" : "flua_math_fmod";
  if (k >= Sin && k <= LogBase) {
    constexpr StringView functions[] = {"flua_math_sin",  "flua_math_cos",  "flua_math_tan",    "flua_math_asin",
                                        "flua_math_acos", "flua_math_atan", "flua_math_exp",    "flua_math_deg",
                                        "flua_math_rad",  "flua_math_log",  "flua_math_logbase"};
    return functions[k - Sin];
  }
  return {};
}

Node *Arithmetic::real(IRBuilder ir, Node *n) {
  return n->ty == Ty::F64 ? n : ir.make(Op::SIToF, Ty::F64, {n});
}

Op Arithmetic::relation(StringView op) {
  return op.starts_with("EQ")   ? Op::Eq
         : op.starts_with("LT") ? Op::Slt
         : op.starts_with("LE") ? Op::Sle
         : op == "GTI"          ? Op::Sgt
                                : Op::Sge;
}

Node *Arithmetic::compare(Emitter &out, Op test, Node *x, Node *y) {
  auto ir = out.b();
  if (x->ty == y->ty) {
    if (x->ty == Ty::F64)
      test = test == Op::Eq    ? Op::FEq
             : test == Op::Slt ? Op::FLt
             : test == Op::Sle ? Op::FLe
             : test == Op::Sgt ? Op::FGt
                               : Op::FGe;
    return ir.cmp(test, x, y);
  }
  bool flip = x->ty == Ty::F64;
  if (flip) std::swap(x, y);
  Node *c = out.call(helper(out.m, "flua_compare_if"), {x, y});
  auto *equal = ir.cmp(Op::Eq, c, out.integer(0));
  if (test == Op::Eq) return equal;
  int order = ((test == Op::Slt || test == Op::Sle) != flip) ? -1 : 1;
  auto *strict = ir.cmp(Op::Eq, c, out.integer(order));
  return test == Op::Slt || test == Op::Sgt ? strict : ir.make(Op::Or, Ty::I32, {strict, equal});
}

Node *Arithmetic::forlimit(Emitter &out, Node *v, Node *up, Node *&valid) {
  auto ir = out.b();
  auto *lo = ir.make(Op::FConst, Ty::F64);
  lo->fimm = -0x1p63;
  auto *hi = ir.make(Op::FConst, Ty::F64);
  hi->fimm = 0x1p63;
  auto *above = ir.cmp(Op::FGe, v, hi);
  auto *can_ascend = ir.cmp(Op::FGe, v, lo);
  auto *can_descend = ir.cmp(Op::Eq, above, out.integer(0));
  valid = ir.select(up, can_ascend, can_descend);
  return out.call(helper(out.m, "flua_forlimit"), {v, up});
}

Node *Arithmetic::shift(IRBuilder ir, Node *x, Node *y, bool left) {
  auto *zero = ir.constant(Ty::I64, 0);
  auto *negative = ir.cmp(Op::Slt, y, zero);
  auto *distance = ir.select(negative, ir.make(Op::Neg, Ty::I64, {y}), y);
  auto *n = ir.make(Op::And, Ty::I64, {distance, ir.constant(Ty::I64, 63)});
  auto *l = ir.make(Op::Shl, Ty::I64, {x, n});
  auto *r = ir.make(Op::Shr, Ty::I64, {x, n});
  auto *shifted = ir.select(negative, left ? r : l, left ? l : r);
  return ir.select(ir.cmp(Op::Ult, distance, ir.constant(Ty::I64, 64)), shifted, zero);
}

Node *Arithmetic::lower(Emitter &out, Kind k, Node *x, Node *y) {
  auto ir = out.b();
  Ty ty = result(k, x->ty, y->ty);
  bool fp = ty == Ty::F64;
  if (fp) {
    x = real(ir, x);
    y = real(ir, y);
  }
  switch (k) {
  case Add:
    return ir.make(fp ? Op::FAdd : Op::Add, ty, {x, y});
  case Sub:
    return ir.make(fp ? Op::FSub : Op::Sub, ty, {x, y});
  case Mul:
    return ir.make(fp ? Op::FMul : Op::Mul, ty, {x, y});
  case Neg:
    return ir.make(fp ? Op::FNeg : Op::Neg, ty, {x});
  case RealDiv:
    return ir.make(Op::FDiv, ty, {x, y});
  case BitAnd:
    return ir.make(Op::And, ty, {x, y});
  case BitOr:
    return ir.make(Op::Or, ty, {x, y});
  case BitXor:
    return ir.make(Op::Xor, ty, {x, y});
  case BitNot:
    return ir.make(Op::Not, ty, {x});
  case Left:
  case Right:
    return shift(ir, x, y, k == Left);
  case Abs: {
    if (fp) return ir.make(Op::FAbs, ty, {x});
    auto *negative = ir.cmp(Op::Slt, x, ir.constant(ty, 0));
    return ir.select(negative, ir.make(Op::Neg, ty, {x}), x);
  }
  case Sqrt:
    return ir.make(Op::FSqrt, ty, {x});
  case Min:
  case Max: {
    Op cond = k == Min ? (fp ? Op::FLt : Op::Slt) : (fp ? Op::FGt : Op::Sgt);
    return ir.select(ir.cmp(cond, y, x), y, x);
  }
  case Sin:
  case Cos:
  case Tan:
  case Asin:
  case Acos:
  case Exp:
  case Deg:
  case Rad:
  case Log:
    return out.call(helper(out.m, String(library(k, ty))), {x});
  case Atan:
  case LogBase:
  case Rem:
  case Mod:
  case FloorDiv:
  case Power:
    return out.call(helper(out.m, String(library(k, ty))), {x, y});
  default:
    Ftl::fatal("invalid FLua arithmetic");
  }
}

}
