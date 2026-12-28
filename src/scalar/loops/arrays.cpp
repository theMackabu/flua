#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

int Plan::buffer_id(int table) const {
  for (size_t j = 0; j < buffers.size(); j++)
    if (buffers[j].table == table) return int(j);
  return -1;
}

int Plan::length(Value table) const {
  if (table.tag != Table) return -1;
  if (row_views.count(table.id)) return layouts[row_views.at(table.id).layout].sequence;
  int id = buffer_id(table.id);
  if (id < 0) return virtual_length(table);
  return buffers[id].filling < 0 && !buffers[id].dynamic() ? buffers[id].length : -1;
}

bool Plan::sequence_size(Value t, Value &result) {
  if (t.tag != Table || growing_id(t.id) >= 0) return false;
  int id = buffer_id(t.id);
  if (id >= 0 && buffers[id].dynamic() && buffers[id].filling < 0) {
    result = emit(BufferLength, {}, {}, Int);
    steps.back().buffer = id;
    return true;
  }
  int n = length(t);
  if (n < 0) return false;
  result = integer(n);
  return true;
}

int Plan::outer_loop(int active) const {
  while (loops[active].parent >= 0)
    active = loops[active].parent;
  return active;
}

void Plan::observe(int active, Value table) {
  loops[outer_loop(active)].observed.push_back(table.id);
}

Tag Plan::storage_type(Value item) {
  if (item.tag == Bool || item.tag == Predicate) return Predicate;
  return item.number() ? item.tag : Unknown;
}

bool Plan::add_buffer(Buffer data, int outer) {
  size_t bytes = size_t(data.length) * data.width();
  data.heap = data.dynamic() || stack_bytes + bytes > 8192;
  if (data.heap && heap_bytes + bytes > 134217728) return false;
  if (data.dynamic()) ++dynamic_buffers;
  if (data.tag == Predicate) ++boolean_buffers;
  if (data.heap) heap_bytes += bytes;
  else stack_bytes += bytes;
  if (outer < 0) {
    steps.push_back({CreateArray});
    steps.back().buffer = int(buffers.size());
  } else loops[outer].initialize.push_back(int(buffers.size()));
  buffers.push_back(std::move(data));
  return true;
}

bool Plan::array_access(int active, Value table, Value key, Value &item, bool store) {
  if (table.tag != Table || key.tag != Int || row_views.count(table.id)) return false;
  if (dictionaries.count(table.id) || growing_id(table.id) >= 0) return false;
  bool record = store && item.tag == Table;
  if (store && !record && storage_type(item) == Unknown) return false;
  if (store && value_records.count(table.id)) return false;
  int id = buffer_id(table.id);
  if (id >= 0 && buffers[id].filling < 0 && !known(key) && prove_subscript(active, key, buffers[id])) {
    if (steps[key.id].action != BeginLoop) ++affine_accesses;
    return array_element(active, table, key, item, store, id);
  }
  int index_loop = -1;
  i64 first = 1, last = 1, stride = 0;
  bool from_one = false;
  Value bound;
  if (auto *fixed = known(key)) first = last = fixed->integer;
  else {
    for (int l = active; l >= 0; l = loops[l].parent)
      if (loops[l].index == key.id) index_loop = l;
    if (index_loop < 0) return false;
    const auto &loop = loops[index_loop];
    bool ascending = forward(loop.stride);
    if (known(loop.stride)) stride = known(loop.stride)->integer;
    auto low = ascending ? loop.first : loop.last;
    from_one = low.tag == Int && known(low) && known(low)->integer == 1;
    if (loop.may_skip) {
      if (!positive_index(low, loop.parent)) return false;
      bound = ascending ? loop.last : loop.first;
      if (steps[bound.id].action == BufferLength) bound = buffers[steps[bound.id].buffer].bound;
      if (!bound.number()) return false;
      if (bound.tag == Int && known(bound) && id >= 0 && !buffers[id].dynamic()) {
        last = known(bound)->integer;
        bound = {};
      }
    } else {
      first = known(loop.first)->integer;
      last = known(loop.last)->integer;
    }
  }
  if (first < 1 || last < 1) return false;
  if (id < 0) {
    if (active < 0) return false;
    int outer = outer_loop(active);
    if (table.id >= loops[outer].local_base) return false;
    int size = virtual_length(table);
    bool fill = size == 0;
    bool dynamic = bound.tag != Unknown;
    if (size < 0 || (dynamic && !fill)) return false;
    if (fill) {
      if (!store || outer != active || index_loop != active) return false;
      if (!from_one || (stride != 1 && stride != -1)) return false;
      if (first > 16777216 || last > 16777216) return false;
      size = dynamic ? 0 : int(first > last ? first : last);
    }
    if (!dynamic && (first > size || last > size)) return false;
    Buffer data{table.id, size, fill ? storage_type(item) : Unknown, false};
    if (dynamic) data.bound = bound;
    if (fill) data.filling = active;
    else {
      for (int j = 1; j <= size; j++) {
        Value v = tables[table.id].at("#" + std::to_string(j));
        if (storage_type(v) == Unknown || (j > 1 && storage_type(v) != data.tag)) return false;
        data.tag = storage_type(v);
        data.initial.push_back(v);
      }
    }
    if (record) return fill && create_columns(active, table.id, key, item, data);
    id = int(buffers.size());
    if (!add_buffer(std::move(data), outer)) return false;
  }
  const auto &data = buffers[id];
  if (data.filling >= 0 && index_loop != data.filling) return false;
  if (data.dynamic() || bound.tag != Unknown) {
    if (!data.dynamic() || bound.tag == Unknown || data.bound.id != bound.id) return false;
  } else if (first > data.length || last > data.length) {
    if (!store && known(key)) {
      item = literal({BC_NIL});
      return true;
    }
    return false;
  }
  return array_element(active, table, key, item, store, id);
}

bool Plan::array_element(int active, Value table, Value key, Value &item, bool store, int id) {
  const auto &data = buffers[id];
  if (row_arrays.count(table.id)) return !store && row_at(table.id, key, item);
  if (store) {
    if (storage_type(item) != data.tag) return false;
    if (active >= 0) {
      for (int seen : loops[outer_loop(active)].observed)
        if (seen == table.id) return false;
    }
    emit(WriteArray, key, item, Unknown);
  } else item = emit(ReadArray, key, {}, data.tag);
  steps.back().buffer = id;
  return true;
}

bool Plan::reduction(const BCProto &p, const Vec<Value> &regs, int first, int end) const {
  if (p.upvalues || p.vararg || p.params != end - first || p.count > 256) return false;
  bool saw_array = false;
  for (int j = first; j < end; j++) {
    auto v = regs[j];
    if (v.number()) continue;
    if (v.tag != Table || meta.count(v.id) || buffer_id(v.id) < 0) return false;
    for (auto &pair : tables[v.id])
      if (!pair.second.number()) return false;
    saw_array = true;
  }
  if (!saw_array) return false;
  for (int pc = 0; pc < p.count; pc++) {
    auto &i = p.ops[pc];
    StringView op = i.name;
    if (op == "MOVE" || op == "LOADI" || op == "LOADF" || op == "LEN" || op == "GETTABLE" || op == "GETI" ||
        op == "JMP" || op == "FORPREP" || op == "FORLOOP" || op == "RETURN" || op == "RETURN1" || op == "RETURN0" ||
        op == "LT" || op == "LE" || op == "EQ" || op == "EQI" || op == "LTI" || op == "GTI" || op == "LEI" ||
        op == "GEI" || op.starts_with("MMBIN") || Arithmetic::decode(op) != Arithmetic::Invalid)
      continue;
    if (op == "LOADK") {
      auto tag = bc_constant(&p, i.bx).type;
      if (tag == BC_INT || tag == BC_FLOAT) continue;
    }
    return false;
  }
  return true;
}

}
