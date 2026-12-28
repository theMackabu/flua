#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

int Plan::growing_id(int table) const {
  for (size_t j = 0; j < growing.size(); ++j)
    if (growing[j].table == table && !growing[j].finished) return int(j);
  return -1;
}

int Plan::start_growing(int active, Value table) {
  if (!bundle || active < 0 || isolated_loop >= 0 || table.tag != Table) return -1;
  int id = table.id, outer = outer_loop(active);
  int existing = growing_id(id);
  if (existing >= 0) return existing;
  if (growing.size() >= 32 || loops[outer].conditional || id >= loops[outer].local_base || !tables[id].empty() ||
      contains(loops[outer].observed, id) || meta.count(id) || buffer_id(id) >= 0 || row_views.count(id) ||
      row_arrays.count(id) || dictionaries.count(id) || value_records.count(id) || ended_tables.count(id))
    return -1;
  for (const auto &item : meta)
    if (item.second == id) return -1;
  int slot = int(growing.size());
  growing.push_back({id});
  loops[outer].builders.push_back(slot);
  return slot;
}

Value Plan::growing_size(int id, int active) {
  auto size = emit(GrowingSize, {Unknown, id}, {}, Int);
  length_reads[size.id] = {active, growing[id].writes};
  return size;
}

bool Plan::append_element(int slot, int active, Value value, Value index) {
  if (slot < 0 || active < 0 || isolated_loop >= 0) return false;
  auto &array = growing[slot];
  Tag tag = storage_type(value);
  if (tag == Unknown || (array.tag != Unknown && array.tag != tag)) return false;
  if (index.tag != Unknown) {
    if (index.tag != Int) return false;
    const auto &add = steps[index.id];
    if (add.action != Calculate || add.calc != Arithmetic::Add) return false;
    Value len = add.x, one = add.y;
    if (known(len)) std::swap(len, one);
    if (one.tag != Int || !known(one) || known(one)->integer != 1 || !length_reads.count(len.id)) return false;
    auto read = length_reads.at(len.id);
    if (read.loop != active || read.writes != array.writes || steps[len.id].x.id != slot) return false;
  }
  array.tag = tag;
  ++array.writes;
  emit(AppendValue, {Unknown, slot}, value, Unknown);
  return true;
}

bool Plan::finish_growing(int slot) {
  auto &array = growing[slot];
  if (array.tag == Unknown) return false;
  array.finished = true;
  Buffer data{array.table, 0, array.tag, true};
  data.bound = emit(GrowingSize, {Unknown, slot}, {}, Int);
  steps.push_back({TakeArray, {Unknown, slot}, data.bound});
  steps.back().buffer = int(buffers.size());
  ++dynamic_buffers;
  if (array.tag == Predicate) ++boolean_buffers;
  buffers.push_back(std::move(data));
  return true;
}

}
