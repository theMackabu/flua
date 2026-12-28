#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::text_result(TextKind kind) {
  return kind < CompareText;
}

Value Plan::text_op(TextKind kind, Value a, Value b, Value c) {
  bool owned = text_result(kind);
  if (owned) ++owned_texts;
  text_ops.push_back({kind, a, b, c});
  return emit(OperateText, {Unknown, int(text_ops.size()) - 1}, {}, owned ? Owned : Int);
}

bool Plan::as_text(Value x, Value &result) {
  if (x.text()) result = x;
  else if (x.number() && !known(x)) result = text_op(x.tag == Int ? RenderInt : RenderFloat, x, {}, {});
  else {
    String s;
    if (!append(s, x)) return false;
    result = bytes(s);
  }
  return result.tag != Unknown;
}

bool Plan::concat(const Vec<Value> &regs, int from, int count, Value &result) {
  bool fixed = true;
  for (int j = 0; j < count; j++)
    fixed &= known(regs[from + j]) != nullptr;
  if (fixed) {
    String text;
    for (int j = 0; j < count; j++)
      if (!append(text, regs[from + j])) return false;
    result = bytes(text);
    return result.tag != Unknown;
  }
  Vec<Value> parts;
  for (int j = 0; j < count; j++) {
    Value text;
    if (!as_text(regs[from + j], text)) return false;
    parts.push_back(text);
  }
  result = join_parts(parts);
  return result.tag != Unknown;
}

Value Plan::join_parts(Vec<Value> &parts) {
  if (parts.empty()) return bytes("");
  while (parts.size() > 1) {
    size_t used = 0;
    for (size_t j = 0; j < parts.size(); j += 2)
      parts[used++] = j + 1 == parts.size() ? parts[j] : text_op(JoinText, parts[j], parts[j + 1], {});
    parts.resize(used);
  }
  return parts[0];
}

bool Plan::byte_in_range(Value text, Value index) const {
  if (index.tag != Int) return false;
  if (text.tag == Span) {
    int minimum = borrows[steps[text.id].x.id].minimum;
    if (known(index) && known(index)->integer >= 1 && known(index)->integer <= minimum) return true;
    if (minimum > 0 && steps[index.id].action == TextLength && steps[index.id].x.id == text.id) return true;
  }
  for (auto &loop : loops)
    if (loop.index == index.id) {
      bool ascending = forward(loop.stride);
      Value low = ascending ? loop.first : loop.last, high = ascending ? loop.last : loop.first;
      if (!known(low) || known(low)->integer < 1) return false;
      if (text.tag == Bytes && known(high) && high.tag == Int) return known(high)->integer <= i64(known(text)->length);
      const auto &extent = steps[high.id];
      return extent.action == TextLength && extent.x.id == text.id;
    }
  return false;
}

bool Plan::bounded_digits(Value text, int depth) {
  if (depth >= 16 || !text.text()) return false;
  auto &step = steps[text.id];
  if (text.tag == TextPtr && step.action == Parameter) {
    int j = step.x.id - 2;
    if (j < 0 || j >= int(assumptions.size()) || assumptions[j].type != TextPtr) return false;
    assumptions[j].bounded_digits = true;
    return true;
  }
  int run = 0;
  bool delimiter = false;
  auto check = [&](Value v) {
    if (v.tag != Bytes) return false;
    auto *k = known(v);
    for (size_t j = 0; j < k->length; j++) {
      char c = k->bytes[j];
      if (c >= '0' && c <= '9') {
        if (++run > 18) return false;
      } else {
        run = 0;
        delimiter = true;
      }
    }
    return true;
  };
  if (text.tag == Bytes) return check(text);
  if (text.tag != Owned || step.action != OperateText) return false;
  auto &op = text_ops[step.x.id];
  if (op.kind == Upper || op.kind == Lower || op.kind == Reverse || op.kind == Slice)
    return bounded_digits(op.a, depth + 1);
  if (op.kind != Repeat || !check(op.a) || !check(op.c) || !delimiter) return false;
  return check(op.a) && check(op.c) && check(op.a);
}

bool Plan::prove_utf8(Value s, int depth) {
  if (depth >= 32 || !s.text()) return false;
  if (utf8_values.count(s.id)) return true;
  auto &step = steps[s.id];
  if (s.tag == Bytes) {
    auto *k = known(s);
    if (!bc_valid_utf8(k->bytes, k->length)) return false;
  } else if (s.tag == TextPtr && step.action == Parameter) {
    int id = step.x.id - 2;
    if (id < 0 || id >= int(assumptions.size()) || assumptions[id].type != TextPtr) return false;
    assumptions[id].valid_utf8 = true;
  } else if (s.tag == Owned && step.action == OperateText) {
    auto &op = text_ops[step.x.id];
    if (op.kind == JoinText || op.kind == Repeat) {
      if (!prove_utf8(op.a, depth + 1) || !prove_utf8(op.kind == JoinText ? op.b : op.c, depth + 1)) return false;
    } else if (op.kind != RenderInt && op.kind != RenderFloat) return false;
  } else return false;
  utf8_values.insert(s.id);
  return true;
}

bool Plan::checked_byte(const Vec<Value> &regs, int a, int end, Vec<Value> &results) {
  if (end < a + 2 || end > a + 3 || !regs[a + 1].text()) return false;
  Value text = regs[a + 1];
  Value pos = end == a + 2 || regs[a + 2].tag == Nil ? integer(1) : regs[a + 2];
  if (pos.tag != Int || (known(text) && known(pos)) || byte_in_range(text, pos)) return false;
  if (text.tag == Span && known(pos)) {
    int minimum = borrows[steps[text.id].x.id].minimum;
    i64 k = known(pos)->integer;
    if (k >= -minimum && k < 0) return false;
  }
  Value result = text_op(CheckedByte, text, pos, {});
  result.tag = OptionalInt;
  ++byte_checks;
  results.push_back(result);
  return true;
}

bool Plan::text_call(int id, const Vec<Value> &regs, int first, int end, Vec<Value> &results) {
  bool fixed = true;
  for (int j = first; j < end; j++)
    fixed &= known(regs[j]) != nullptr;
  int n = end - first;
  StringView name = bc_pure_name(id);
  if (fixed) {
    bool large = name == "rep" && (n == 2 || n == 3) && regs[first].tag == Bytes && regs[first + 1].tag == Int &&
                 known(regs[first + 1])->integer > 4096;
    if (!large) return fold_builtin(id, regs, first, end, results);
  }
  if (!n || !regs[first].text()) return false;
  Value s = regs[first], result;
  if (n == 1 && id == bc_pure_id(1, "len", 3) && prove_utf8(s)) {
    results.push_back(text_op(Codepoints, s, {}, {}));
    return true;
  }
  if (name == "format") return format_text(id, regs, first, end, results);
  if (name == "len" && n == 1) result = emit(TextLength, s, {}, Int);
  else if ((name == "upper" || name == "lower" || name == "reverse") && n == 1) {
    result = text_op(name == "upper" ? Upper : name == "lower" ? Lower : Reverse, s, {}, {});
  } else if (name == "sub" && (n == 2 || n == 3)) {
    Value lo = regs[first + 1], hi = n == 3 && regs[first + 2].tag != Nil ? regs[first + 2] : integer(-1);
    if (lo.tag != Int || hi.tag != Int) return false;
    if (s.tag == Owned) result = text_op(Slice, s, lo, hi);
    else {
      Value size = text_op(SliceSize, s, lo, hi);
      Value start = text_op(SliceOffset, s, lo, size);
      Borrow view{-1, start, 0, 37, false};
      view.owner = s;
      int slot = int(borrows.size());
      borrows.push_back(view);
      result = emit(ScanView, {Unknown, slot}, size, Span);
    }
  } else if (name == "rep" && (n == 2 || n == 3)) {
    Value count = regs[first + 1], sep = n == 3 && regs[first + 2].tag != Nil ? regs[first + 2] : bytes("");
    if (!sep.text() || count.tag != Int) return false;
    if (known(s) && known(sep)) {
      size_t unit = known(s)->length + known(sep)->length;
      if (unit && !limit_input(count, i64((1u << 30) / unit))) return false;
    } else if (!known(count) || known(count)->integer > 65536) return false;
    result = text_op(Repeat, s, count, sep);
  } else if (name == "byte" && s.tag == Span && n >= 1 && n <= 3) {
    auto &span = borrows[steps[s.id].x.id];
    Value size = steps[s.id].y;
    Value lo = n < 2 || regs[first + 1].tag == Nil ? integer(1) : regs[first + 1];
    Value hi = n < 3 || regs[first + 2].tag == Nil ? lo : regs[first + 2];
    if (lo.tag != Int || hi.tag != Int) return false;
    if (lo.id == hi.id && byte_in_range(s, lo)) {
      results.push_back(text_op(GetByte, s, lo, {}));
      return true;
    }
    if (!known(lo) || !known(hi)) return false;
    i64 start = known(lo)->integer, stop = known(hi)->integer;
    if (start > stop || stop > span.minimum || start < -span.minimum || (start <= 0 && stop >= 0)) return false;
    for (i64 j = start; j <= stop; ++j) {
      Value pos;
      if (j > 0) pos = integer(j);
      else if (!calculate(Arithmetic::Add, size, integer(1 + j), pos)) return false;
      results.push_back(text_op(GetByte, s, pos, {}));
    }
    return true;
  } else if (name == "byte" && n == 2 && byte_in_range(s, regs[first + 1]))
    result = text_op(GetByte, s, regs[first + 1], {});
  else return false;
  results.push_back(result);
  return true;
}

bool Plan::schedule_text_drops() {
  if (!owned_texts) return true;
  plan_outputs();
  text_needed.resize(steps.size(), 0);
  auto owner = [&](Value x) {
    while (x.tag == Span || x.tag == OptionalSpan)
      x = borrows[steps[x.id].x.id].owner;
    return x;
  };
  auto demand = [&](Value x) {
    x = owner(x);
    if (x.tag == Owned && !streamed[x.id]) text_needed[x.id] = 1;
  };
  for (int j = int(steps.size()) - 1; j >= 0; j--) {
    auto &s = steps[j];
    if (streamed[j]) continue;
    if (s.action == Output && s.output >= 0) {
      for (auto x : output_parts[s.output])
        demand(x);
    } else if (s.action == OperateText) {
      auto &op = text_ops[s.x.id];
      if (text_needed[j] || !text_result(op.kind) || op.kind == Quote || op.kind == Replace) {
        demand(op.a);
        demand(op.b);
        demand(op.c);
      }
      if (!text_needed[j] && text_result(op.kind)) ++length_only;
    } else if (s.action != TextLength) {
      demand(s.x);
      demand(s.y);
    }
  }
  struct Scope {
    int parent, other = -1, after = -1;
  };
  Vec<Scope> scopes{{-1}};
  Vec<int> at(steps.size(), 0), last(steps.size(), -1);
  int current = 0;
  for (int j = 0; j < int(steps.size()); j++) {
    auto &s = steps[j];
    at[j] = current;
    if (s.action == BeginLoop || s.action == Branch) {
      scopes.push_back({current});
      current = int(scopes.size()) - 1;
    } else if (s.action == Alternate) {
      scopes.push_back({scopes[current].parent, current});
      current = int(scopes.size()) - 1;
    } else if (s.action == EndLoop || s.action == Join) {
      scopes[current].after = j + 1;
      if (scopes[current].other >= 0) scopes[scopes[current].other].after = j + 1;
      current = scopes[current].parent;
    } else if (s.action == OperateText) {
      auto kind = text_ops[s.x.id].kind;
      if (text_result(kind) && text_needed[j]) last[j] = j + 1;
    }
  }
  for (int j = 0; j < int(steps.size()); j++) {
    auto &s = steps[j];
    auto use = [&](Value v) {
      v = owner(v);
      if (v.tag != Owned || !text_needed[v.id]) return true;
      if (v.id < 0 || v.id >= j || last[v.id] < 0) return false;
      int pos = j + 1;
      for (int block = at[j]; block != at[v.id]; block = scopes[block].parent) {
        if (block <= 0 || scopes[block].after < 0) return false;
        pos = scopes[block].after;
      }
      last[v.id] = std::max(last[v.id], pos);
      return true;
    };
    if (streamed[j]) continue;
    if (s.action == Output && s.output >= 0) {
      for (auto x : output_parts[s.output])
        if (!use(x)) return false;
    } else if (!use(s.x) || !use(s.y)) return false;
    if (s.action == OperateText) {
      auto &op = text_ops[s.x.id];
      if (!use(op.a) || !use(op.b) || !use(op.c)) return false;
    }
  }
  text_drops.resize(steps.size() + 1, -1);
  text_next.resize(steps.size(), -1);
  for (int j = 0; j < int(steps.size()); j++)
    if (last[j] >= 0) {
      int when = last[j];
      while (when < int(steps.size()) && steps[when].action == Merge)
        ++when;
      text_next[j] = text_drops[when];
      text_drops[when] = j;
    }
  return true;
}

}
