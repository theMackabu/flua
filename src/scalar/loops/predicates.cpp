#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

Value Plan::predicate(Op condition, Value x, Value y, bool invert) {
  auto value = emit(CompareValue, x, y, Predicate);
  steps.back().test = condition;
  steps.back().jump_true = invert;
  return value;
}

bool Plan::compare_value(StringView op, Value x, Value y, const BCProto &p, int &pc, Vec<Value> &r, Diamond &branch) {
  bool eq = op.starts_with("EQ");
  if (eq && (x.tag == OptionalInt || y.tag == OptionalInt)) {
    if (x.tag != OptionalInt) std::swap(x, y);
    if (y.tag == Nil) return use_predicate(predicate(Op::Eq, x, {}), p, pc, r, branch);
    if (y.tag != Int && y.tag != OptionalInt) return false;
    return use_predicate(emit(DictionaryEqual, x, y, Predicate), p, pc, r, branch);
  }
  if (eq && ((x.optional_text() && y.tag == Nil) || (y.optional_text() && x.tag == Nil)))
    return use_predicate(predicate(Op::Eq, x.optional_text() ? x : y, {}), p, pc, r, branch);
  bool text = (x.text() || (eq && x.optional())) && (y.text() || (eq && y.optional()));
  if (text) {
    x = text_op(CompareText, x, y, {});
    y = integer(0);
  }
  if (eq && x.tag == Nil && y.tag == Argument) std::swap(x, y);
  if (!(x.number() && y.number()) && !(eq && x.tag == Argument && y.tag == Nil) &&
      !(eq && (x.tag == Bool || x.tag == Predicate) && (y.tag == Bool || y.tag == Predicate)))
    return false;
  return use_predicate(predicate(Arithmetic::relation(op), x, y), p, pc, r, branch);
}

bool Plan::use_predicate(Value cond, const BCProto &p, int &pc, Vec<Value> &r, Diamond &branch) {
  if (pc + 3 < p.count && p.ops[pc + 1].sj == 1 && StringView(p.ops[pc + 2].name) == "LFALSESKIP" &&
      StringView(p.ops[pc + 3].name) == "LOADTRUE" && p.ops[pc + 2].a == p.ops[pc + 3].a) {
    r[p.ops[pc + 2].a] = p.ops[pc].k ? cond : predicate(Op::Eq, cond, {});
    pc += 3;
    return true;
  }
  return branch.begin(*this, p, pc, r, Op::Ne, cond, {});
}

}
