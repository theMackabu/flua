#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::search_call(const Vec<Value> &r, int a, int end, int wanted, Vec<Value> &results) {
  bool find = r[a].tag == Find;
  if (end < a + 3 || end > a + (find ? 5 : 4) || !r[a + 1].text() || !r[a + 2].text() || searches.size() >= 64)
    return false;
  Value start = end > a + 3 && r[a + 3].tag != Nil ? r[a + 3] : integer(1);
  if (start.tag != Int) return false;
  bool plain = false;
  if (find && end > a + 4 && r[a + 4].tag != Nil) {
    if (r[a + 4].tag != Bool) return false;
    plain = truth(r[a + 4]);
  }
  auto *key = known(r[a + 2]);
  if (!plain && !key) return false;
  StringView pattern = key ? StringView(key->bytes, key->length) : StringView{};
  Search plan;
  Value needle;
  if (plain || pattern.empty() || (find && pattern.find_first_of("^$*+?.([%-") == StringView::npos)) {
    needle = r[a + 2];
    plan.pattern.implicit = true;
    plan.pattern.groups.push_back({0, 1, false});
  } else {
    if (pattern.starts_with("^")) {
      plan.pattern.anchored = true;
      pattern.remove_prefix(1);
    }
    if (!parse_pattern(pattern, plan.pattern)) return false;
  }
  int size = find ? 2 + (plan.pattern.implicit ? 0 : int(plan.pattern.groups.size())) : int(plan.pattern.groups.size());
  if (wanted) size = std::min(size, wanted - 1);
  int index = int(searches.size());
  searches.push_back(std::move(plan));
  if (!size) return true;
  text_op(Locate, r[a + 1], start, needle);
  text_ops.back().search = index;
  const auto &groups = searches[index].pattern.groups;
  for (int j = 0; j < size; j++) {
    int slot = j - (find ? 2 : 0);
    Value v;
    if (slot < 0 || groups[slot].position) v = emit(SearchPosition, {Unknown, index}, {Unknown, slot}, OptionalInt);
    else {
      Borrow view{-1, {}, 0, 37, false};
      if (!searches[index].pattern.atoms.empty()) view = borrow_info(searches[index].pattern, groups[slot]);
      int id = int(borrows.size());
      view.query = index;
      view.group = slot;
      view.owner = r[a + 1];
      borrows.push_back(view);
      Value len = emit(CaptureSize, {Unknown, id}, {}, Int);
      v = emit(ScanView, {Unknown, id}, len, OptionalSpan);
    }
    match_group[v.id] = index;
    results.push_back(v);
  }
  return true;
}

bool Plan::consume_search(const Vec<Value> &regs, int a, int first, int end, Vec<Value> &results) {
  if (first <= a || first + 1 >= end) return false;
  Value test = regs[first];
  if (regs[a].tag == Print) {
    for (int j = a + 1; j < end; j++) {
      Value v = regs[j];
      if (!v.scalar() && !v.text() && !v.optional() && v.tag != Predicate) return false;
      if (j == first + 1) steps.push_back({Branch, test, {}, {}, Op::Ne});
      if (j > a + 1) steps.push_back({Tab});
      steps.push_back({Output, v});
    }
    steps.push_back({Alternate});
    steps.push_back({Join});
    steps.push_back({Line});
    return true;
  }
  if (regs[a].tag != Select || first < a + 2 || regs[a + 1].tag != Bytes) return false;
  auto *key = known(regs[a + 1]);
  if (!key->length || key->bytes[0] != '#') return false;
  steps.push_back({Branch, test, {}, {}, Op::Ne});
  Value hit = integer(end - a - 2);
  steps.push_back({Alternate});
  Value miss = integer(first - a - 1);
  steps.push_back({Join});
  results.push_back(emit(Merge, hit, miss, Int));
  return true;
}

Value Plan::default_capture(Value maybe, Value literal) {
  const auto &source = borrows[steps[maybe.id].x.id];
  auto *k = known(literal);
  Borrow view{-1, {}, std::min(source.minimum, int(k->length)), source.base, source.bounded && k->length <= 18};
  for (size_t j = 0; j < k->length; j++) {
    unsigned c = (unsigned char)k->bytes[j];
    view.base = std::max(view.base, c >= '0' && c <= '9' ? int(c - '0') + 1 : 37);
    if (view.base == 37) break;
  }
  view.owner = maybe;
  view.fallback = literal;
  int id = int(borrows.size());
  borrows.push_back(view);
  Value len = emit(CaptureSize, {Unknown, id}, {}, Int);
  return emit(ScanView, {Unknown, id}, len, Span);
}

}
