#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::write_stdout(const Vec<Value> &r, int first, int end) {
  auto fn = r[first++].tag;
  if (fn == FileWrite || fn == FileFlush) {
    if (first >= end || r[first++].tag != Stdout) return false;
  }
  if (fn == Flush || fn == FileFlush) {
    steps.push_back({FlushOutput});
    return true;
  }
  for (int j = first; j < end; j++) {
    if (!r[j].text() && !r[j].number()) return false;
    steps.push_back({Output, r[j]});
  }
  return true;
}

void Plan::plan_outputs() {
  Vec<int> uses(steps.size(), 0), scope(steps.size(), 0);
  streamed.resize(steps.size(), 0);
  int region = 0;
  auto count = [&](Value v) {
    if (v.tag == Owned) ++uses[v.id];
  };
  for (size_t i = 0; i < steps.size(); i++) {
    auto &s = steps[i];
    if (s.action == BeginLoop || s.action == EndLoop || s.action == Branch || s.action == Alternate || s.action == Join)
      ++region;
    scope[i] = region;
    count(s.x);
    count(s.y);
    if (s.action == OperateText) {
      auto &op = text_ops[s.x.id];
      count(op.a);
      count(op.b);
      count(op.c);
    }
  }
  for (size_t i = 0; i < steps.size(); i++) {
    auto &s = steps[i];
    if (s.action != Output || s.x.tag != Owned) continue;
    Vec<Value> pending{s.x}, parts;
    while (!pending.empty()) {
      auto value = pending.back();
      pending.pop_back();
      if (value.tag == Owned && uses[value.id] == 1 && scope[value.id] == scope[i]) {
        const auto &op = text_ops[steps[value.id].x.id];
        if (op.kind == JoinText || op.kind == RenderInt || op.kind == RenderFloat || op.kind == FormatInt ||
            op.kind == FormatFloat || op.kind == FormatString) {
          streamed[value.id] = 1;
          ++streamed_count;
          if (op.kind == JoinText) {
            pending.push_back(op.b);
            pending.push_back(op.a);
            continue;
          }
          if (op.kind == RenderInt || op.kind == RenderFloat) value = op.a;
        }
      }
      parts.push_back(value);
    }
    if (streamed[s.x.id]) {
      s.output = int(output_parts.size());
      output_parts.push_back(std::move(parts));
    }
  }
}

}
