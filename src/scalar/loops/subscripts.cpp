#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::same_extent(const Buffer &data, Value candidate) const {
  if (!data.dynamic() || candidate.tag != Int) return false;
  if (data.bound.id == candidate.id) return true;
  const auto &s = steps[candidate.id];
  return s.action == BufferLength && buffers[s.buffer].bound.id == data.bound.id;
}

bool Plan::index_term(Value v, int factor, int active, const Buffer &data, IndexForm &form, int depth) const {
  if (v.tag != Int || depth > 8) return false;
  if (auto *k = known(v)) {
    if (k->integer < -0x7fffffffLL || k->integer > 0x7fffffffLL) return false;
    form.shift += factor * k->integer;
    return true;
  }
  if (same_extent(data, v)) {
    form.extents += factor;
    form.raw_bound |= data.bound.id == v.id;
    return true;
  }
  const auto &step = steps[v.id];
  if (step.action == BeginLoop && form.loop < 0) {
    for (int j = active; j >= 0; j = loops[j].parent)
      if (v.id == loops[j].index && loops[j].scan < 0 && loops[j].dictionary < 0) {
        form.loop = j;
        form.sign = factor;
        return true;
      }
    return false;
  }
  if (step.action != Calculate || (step.calc != Arithmetic::Add && step.calc != Arithmetic::Sub)) return false;
  return index_term(step.x, factor, active, data, form, depth + 1) &&
         index_term(step.y, step.calc == Arithmetic::Add ? factor : -factor, active, data, form, depth + 1);
}

bool Plan::upper_gap(Value high, int parent, const Buffer &data, i64 &gap, int depth) {
  if (depth > 16 || high.tag != Int) return false;
  if (auto *n = known(high)) {
    if (data.dynamic() || n->integer < -0x7fffffffLL || n->integer > 0x7fffffffLL) return false;
    gap = i64(data.length) - n->integer;
    return true;
  }
  if (same_extent(data, high)) {
    gap = 0;
    return true;
  }
  auto &s = steps[high.id];
  if (s.action == BeginLoop) {
    for (int j = parent; j >= 0; j = loops[j].parent)
      if (loops[j].index == high.id && loops[j].scan < 0 && loops[j].dictionary < 0)
        return upper_gap(forward(loops[j].stride) ? loops[j].last : loops[j].first, loops[j].parent, data, gap,
                         depth + 1);
    return false;
  }
  if (s.action != Calculate || (s.calc != Arithmetic::Add && s.calc != Arithmetic::Sub) || !same_extent(data, s.x) ||
      s.y.tag != Int || !known(s.y))
    return false;
  i64 delta = known(s.y)->integer;
  if (delta < -0x7fffffffLL || delta > 0x7fffffffLL) return false;
  gap = s.calc == Arithmetic::Sub ? delta : -delta;
  if (gap < 0) return false;
  if (s.x.id != data.bound.id || !gap || steps[s.x.id].action == BufferLength) return true;
  return lower_input(s.x, (-0x7fffffffffffffffLL - 1) + gap);
}

bool Plan::prove_subscript(int active, Value key, const Buffer &data) {
  IndexForm form;
  if (!index_term(key, 1, active, data, form, 0) || form.loop < 0) return false;
  const auto &loop = loops[form.loop];
  bool ascending = forward(loop.stride);
  Value low = ascending ? loop.first : loop.last;
  Value high = ascending ? loop.last : loop.first;
  if (low.tag != Int) return false;
  i64 first = 0, gap = 0;
  if (auto *k = known(low)) first = k->integer;
  else if (positive_index(low, loop.parent)) first = 1;
  else return false;
  if (first < -0x7fffffffLL || first > 0x7fffffffLL || !upper_gap(high, loop.parent, data, gap)) return false;
  if (form.raw_bound && first < 1) return false;
  if (form.sign > 0) return !form.extents && first + form.shift >= 1 && form.shift <= gap;
  if (!data.dynamic()) {
    form.shift -= data.length;
    ++form.extents;
  }
  return form.extents == 1 && gap + form.shift >= 1 && form.shift <= first;
}

}
