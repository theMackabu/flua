#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::substitute(const Vec<Value> &r, int a, int end, Vec<Value> &results) {
  if (end < a + 4 || end > a + 5 || !r[a + 1].text() || r[a + 2].tag != Bytes || r[a + 3].tag != Bytes ||
      substitutions.size() >= 64)
    return false;
  Value max = end == a + 5 && r[a + 4].tag != Nil ? r[a + 4] : integer(0x7fffffffffffffffLL);
  if (max.tag != Int) return false;
  auto *pat = known(r[a + 2]);
  auto *rep = known(r[a + 3]);
  StringView pattern(pat->bytes, pat->length), format(rep->bytes, rep->length);
  Replacement sub;
  if (pattern.starts_with("^")) {
    sub.pattern.anchored = true;
    pattern.remove_prefix(1);
  }
  if (format.size() > 65536 || !parse_pattern(pattern, sub.pattern)) return false;
  String text;
  auto flush = [&] {
    if (!text.empty()) sub.parts.push_back({-1, std::move(text)});
    text.clear();
  };
  for (size_t j = 0; j < format.size(); ++j) {
    if (format[j] != '%') text += format[j];
    else {
      if (++j == format.size()) return false;
      if (format[j] == '%') {
        text += '%';
        continue;
      }
      int group = format[j] - '0';
      if (group < 0 || group > 9 || group > int(sub.pattern.groups.size())) return false;
      flush();
      sub.parts.push_back({group, {}});
      if (sub.parts.size() > 64) return false;
    }
  }
  flush();
  int id = int(substitutions.size());
  substitutions.push_back(std::move(sub));
  results.push_back(text_op(Replace, r[a + 1], max, {Unknown, id}));
  results.push_back(emit(ReplacementCount, {Unknown, id}, {}, Int));
  return true;
}

}
