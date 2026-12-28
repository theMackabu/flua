#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Request::text_test() const {
  return kind != Numeric;
}

bool Request::same(const Request &b) const {
  return kind == b.kind && index == b.index && exact == b.exact && radix == b.radix && has_default == b.has_default &&
         fallback == b.fallback;
}

bool Plan::argument_in_range(Value index) const {
  for (const auto &loop : loops) {
    if (loop.index != index.id || loop.iterator) continue;
    bool ascending = forward(loop.stride);
    Value lo = ascending ? loop.first : loop.last;
    Value hi = ascending ? loop.last : loop.first;
    return lo.tag == Int && known(lo) && known(lo)->integer >= 1 && hi.tag == Int && steps[hi.id].action == ArgCount;
  }
  return false;
}

Value Plan::argument_at(Value index) {
  if (auto *k = known(index)) {
    for (size_t j = 0; j < assumptions.size(); j++) {
      const auto &fact = assumptions[j];
      if (fact.request.index != k->integer) continue;
      if (fact.request.kind == Request::MemoryError && fact.type == TextPtr) return bytes(bc_memory_message());
      if (fact.request.kind == Request::Presence)
        return fact.type == Nil ? literal({BC_NIL}) : emit(Parameter, {Unknown, int(j) + 2}, {}, TextPtr);
    }
    if (!maybe_missing) {
      maybe_missing = true;
      optional_index = k->integer;
    }
  }
  return emit(ArgAt, index, {}, argument_in_range(index) ? TextPtr : Argument);
}

bool Plan::immutable_argument(Value text, i64 &index) const {
  const auto &step = steps[text.id];
  if (step.action == ArgAt && known(step.x)) {
    index = known(step.x)->integer;
    return true;
  }
  if (step.action != Parameter || step.x.id < 2) return false;
  int j = step.x.id - 2;
  if (j >= int(assumptions.size()) || assumptions[j].request.kind != Request::Presence) return false;
  index = assumptions[j].request.index;
  return true;
}

bool Plan::input_memory_error(Value text, bool &matches) {
  Request key;
  key.kind = Request::MemoryError;
  if (!immutable_argument(text, key.index)) return false;
  for (const auto &fact : assumptions)
    if (fact.request.same(key)) {
      matches = fact.type == TextPtr;
      return true;
    }
  split_input = true;
  request = key;
  return false;
}

bool Plan::parse_number(Value text, bool exact, Value &result, int radix) {
  if (text.optional_text() && (!exact || radix)) return false;
  if (text.tag == OptionalInt) {
    if (radix) return false;
    result = text;
    return true;
  }
  if (text.tag == Span) {
    const auto &view = borrows[steps[text.id].x.id];
    int base = radix ? radix : 10;
    if (view.minimum && view.base <= base && (radix || view.bounded || (!exact && bounded_digits(view.owner)))) {
      result = text_op(ParseSpan, text, integer(base), {});
      return true;
    }
  }
  bool dynamic = text.tag == Span || text.tag == Owned || text.optional_text();
  if (text.tag == TextPtr || (text.tag == Argument && !radix)) {
    auto source = steps[text.id].action == DefaultText ? steps[text.id].x : text;
    auto &s = steps[source.id];
    dynamic = s.action != Parameter && (s.action != ArgAt || !known(s.x));
  }
  if (dynamic && (radix || exact)) {
    ++integer_parses;
    result = text_op(ParseInteger, text, integer(radix), {});
    result.tag = OptionalInt;
    return true;
  }
  if (radix && text.tag != Bytes && text.tag != TextPtr) return false;
  if (text.tag == Int || (text.tag == Float && !exact)) {
    result = text;
    return true;
  }
  if (text.tag == Bytes) {
    auto *s = known(text);
    result = literal(bc_number_string(s->bytes, s->length, radix, exact));
    return true;
  }
  if (text.tag == Float) {
    if (!known(text)) return false;
    double n = known(text)->number;
    result = (n >= -0x1p63 && n < 0x1p63 && double(i64(n)) == n) ? integer(i64(n)) : literal({BC_NIL});
    return true;
  }
  if (text.tag != Argument && text.tag != TextPtr) {
    if (text.tag == Unknown || text.tag == Rest || text.tag == Owned || text.tag == Span) return false;
    result = literal({BC_NIL});
    return true;
  }
  Request key;
  key.exact = exact || radix;
  key.radix = radix;
  if (text.tag == TextPtr) {
    const auto &s = steps[text.id];
    if (s.action == DefaultText) {
      key.has_default = true;
      auto *fallback = known(s.y);
      key.fallback = String(fallback->bytes, fallback->length);
      text = s.x;
    } else if (s.action != Parameter) return false;
  }
  if (!immutable_argument(text, key.index)) return false;
  if (maybe_missing && optional_index == key.index) maybe_missing = false;
  for (size_t j = 0; j < assumptions.size(); ++j) {
    auto &fact = assumptions[j];
    if (!key.same(fact.request)) continue;
    result = fact.type == Nil ? literal({BC_NIL}) : emit(Parameter, {Unknown, int(j) + 2}, {}, fact.type);
    return true;
  }
  split_input = true;
  request = std::move(key);
  return false;
}

bool Plan::limit_input(Value value, i64 maximum) {
  if (value.tag != Int) return false;
  if (auto *k = known(value)) return k->integer <= maximum;
  auto &s = steps[value.id];
  if (s.action == Calculate && maximum >= 0) {
    if (s.calc == Arithmetic::Mod && known(s.y) && s.y.tag == Int) {
      i64 d = known(s.y)->integer;
      if (d && (d < 0 || d - 1 <= maximum)) return true;
    }
    if (s.calc == Arithmetic::BitAnd || s.calc == Arithmetic::Min)
      for (auto operand : {s.x, s.y})
        if (operand.tag == Int && known(operand) && known(operand)->integer <= maximum &&
            (s.calc == Arithmetic::Min || known(operand)->integer >= 0))
          return true;
  }
  if (s.action != Parameter || s.x.id < 2 || s.x.id - 2 >= int(assumptions.size())) return false;
  auto &fact = assumptions[s.x.id - 2];
  if (fact.type != Int) return false;
  fact.maximum = std::min(fact.maximum, maximum);
  return true;
}

bool Plan::lower_input(Value v, i64 minimum) {
  const auto &s = steps[v.id];
  if (s.action != Parameter || s.x.id < 2 || s.x.id - 2 >= int(assumptions.size())) return false;
  auto &fact = assumptions[s.x.id - 2];
  if (fact.type != Int) return false;
  fact.minimum = std::max(fact.minimum, minimum);
  return true;
}

bool Plan::has_input_guards() const {
  for (const auto &fact : assumptions)
    if (fact.valid_utf8 || fact.bounded_digits || fact.maximum != 0x7fffffffffffffffLL ||
        fact.minimum != (-0x7fffffffffffffffLL - 1))
      return true;
  return false;
}

}
