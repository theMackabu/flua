#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::row_field(int id, const String &name, Value &value, bool store) {
  const auto &view = row_views.at(id);
  const auto &row = layouts[view.layout];
  for (const auto &column : row.columns) {
    if (name != column.name) continue;
    Tag type = buffers[column.buffer].tag;
    if (store) {
      if (storage_type(value) != type) return false;
      emit(WriteArray, view.index, value, Unknown);
    } else value = emit(ReadArray, view.index, {}, type);
    steps.back().buffer = column.buffer;
    return true;
  }
  if (store) return false;
  value = literal({BC_NIL});
  return true;
}

bool Plan::create_columns(int active, int table, Value key, Value item, const Buffer &shape) {
  int id = item.id;
  if (active < 0 || contains(loops[active].observed, table)) return false;
  if (id < loops[active].local_base || id == table || ended_tables.count(id) || row_views.count(id) ||
      buffer_id(id) >= 0 || weak_modes.count(id) || contains(finalizers, id) || tables[id].empty() ||
      tables[id].size() > 32 || layouts.size() >= 32)
    return false;
  int mt = meta.count(id) ? meta.at(id) : -1;
  if (mt >= loops[active].local_base || (mt >= 0 && weak_modes.count(mt))) return false;
  for (const auto &entry : meta)
    if (entry.second == id) return false;
  RowLayout row{virtual_length(item), mt};
  for (const auto &[name, v] : tables[id]) {
    if ((name[0] != '.' && name[0] != '#') || storage_type(v) == Unknown) return false;
    row.columns.push_back({name, -1});
  }
  sort(row.columns, [](const Column &a, const Column &b) { return a.name < b.name; });
  for (auto &column : row.columns) {
    Value field = tables[id].at(column.name);
    Buffer data = shape;
    data.tag = storage_type(field);
    column.buffer = int(buffers.size());
    if (!add_buffer(std::move(data), active)) return false;
    emit(WriteArray, key, field, Unknown);
    steps.back().buffer = column.buffer;
  }
  int layout = int(layouts.size());
  row_arrays[table] = layout;
  row_views[id] = {layout, key};
  row.views[key.id] = id;
  layouts.push_back(std::move(row));
  return true;
}

bool Plan::row_at(int table, Value key, Value &item) {
  int layout = row_arrays.at(table);
  auto &row = layouts[layout];
  auto existing = row.views.find(key.id);
  if (existing != row.views.end()) {
    item = {Table, existing->second};
    return true;
  }
  if (row_views.size() >= 4096) return false;
  int view = int(tables.size());
  tables.emplace_back();
  if (row.metatable >= 0) meta[view] = row.metatable;
  row.views[key.id] = view;
  row_views[view] = {layout, key};
  item = {Table, view};
  return true;
}

}
