#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::ambiguous_identity(Value a, Value b) const {
  return a.tag == Table && b.tag == Table && a.id != b.id &&
         (value_records.count(a.id) || value_records.count(b.id) || row_views.count(a.id) || row_views.count(b.id));
}

void Plan::open_record(Loop &loop, int slot, Value &value) {
  int id = value.id;
  if (row_views.count(id)) return;
  if (loop.parent >= 0 || loop.replaced.size() >= 8 || value_records.count(id) || buffer_id(id) >= 0 ||
      weak_modes.count(id) || contains(finalizers, id) || tables[id].empty() || tables[id].size() > 16)
    return;
  Vec<String> keys;
  for (auto &[name, v] : tables[id]) {
    if (name[0] != '.' || !v.number()) return;
    keys.push_back(name);
  }
  sort(keys, [](const String &a, const String &b) { return a < b; });
  int copy = int(tables.size());
  tables.emplace_back();
  if (meta.count(id)) {
    int mt = meta.at(id);
    meta[copy] = mt;
  }
  value_records.insert(id);
  value_records.insert(copy);
  for (auto &key : keys) {
    Value before = tables[id].at(key);
    Value field = emit(Carry, before, {}, before.tag);
    tables[copy][key] = field;
    loop.fields.push_back({copy, key, before, field, {}});
  }
  loop.replaced.push_back(slot);
  loop.local_base = int(tables.size());
  value = {Table, copy};
}

bool Plan::close_record(Loop &loop, int slot, Value &value) {
  int copy = loop.header[slot].id;
  if (row_views.count(value.id)) return false;
  if (value.tag != Table || value.id < loop.local_base || buffer_id(value.id) >= 0 || ended_tables.count(value.id) ||
      weak_modes.count(value.id) || contains(finalizers, value.id))
    return false;
  if (meta.count(copy) != meta.count(value.id) || (meta.count(copy) && meta.at(copy) != meta.at(value.id)))
    return false;
  auto &next = tables[value.id];
  if (next.size() != tables[copy].size()) return false;
  for (auto &[key, field] : tables[copy]) {
    auto it = next.find(key);
    if (it == next.end() || it->second.tag != field.tag) return false;
    field = it->second;
  }
  value = {Table, copy};
  ++replacements;
  return true;
}

void Plan::open_fields(const BCProto &p, int pc, int end, Loop &loop) {
  if (tables.empty() || tables.size() > 128) return;
  Vec<String> keys;
  for (int j = pc + 1; j < end && keys.size() < 32; j++) {
    auto &i = p.ops[j];
    StringView op = i.name;
    if (op != "SETFIELD" && op != "SETTABUP") continue;
    auto key = bc_constant(&p, i.b);
    if (key.type != BC_STRING) continue;
    String name = "." + String(key.bytes, key.length);
    if (!contains(keys, name)) keys.push_back(std::move(name));
  }
  for (auto &key : keys)
    for (int table = 0; table < loop.local_base; table++) {
      if (ended_tables.count(table) || value_records.count(table) || row_views.count(table)) continue;
      auto it = tables[table].find(key);
      if (it == tables[table].end() || !it->second.number()) continue;
      Value before = it->second;
      it->second = emit(Carry, before, {}, before.tag);
      loop.fields.push_back({table, key, before, it->second, {}});
      if (loop.fields.size() >= 64) return;
    }
}

bool Plan::loop_store(int active, Value table, Value key, Value value) {
  if (table.tag != Table || key.tag != Bytes || !value.number()) return false;
  const auto *k = known(key);
  String name = "." + String(k->bytes, k->length);
  for (int l = active; l >= 0; l = loops[l].parent) {
    if (table.id >= loops[l].local_base) break;
    bool tracked = false;
    for (const auto &f : loops[l].fields)
      if (f.table == table.id && f.key == name) {
        if (f.before.tag != value.tag) return false;
        tracked = true;
        break;
      }
    if (!tracked) return false;
  }
  return raw_field(table, key, value, true, true);
}

int Plan::virtual_length(Value object) const {
  if (object.tag != Table) return -1;
  const auto &fields = tables[object.id];
  int count = 0;
  for (auto &[name, value] : fields)
    if (name[0] == '#' && name[1] != '-' && name[1] != '0' && value.tag != Nil) {
      if (value.optional() || value.tag == Unknown) return -1;
      ++count;
    }
  for (int i = 1; i <= count; i++) {
    auto it = fields.find("#" + std::to_string(i));
    if (it == fields.end() || it->second.tag == Nil) return -1;
  }
  return count;
}

bool Plan::forward(Value step) const {
  return !known(step) || known(step)->integer > 0;
}

bool Plan::positive_index(Value index, int active) const {
  for (int l = active; l >= 0; l = loops[l].parent) {
    if (index.tag != Int || known(index)) break;
    const auto &loop = loops[l];
    if (loop.index == index.id && loop.scan < 0) index = forward(loop.stride) ? loop.first : loop.last;
  }
  return index.tag == Int && known(index) && known(index)->integer > 0;
}

bool Plan::start_loop(int caller, const BCProto &p, int &pc, Vec<Value> &r, int &active) {
  const auto &i = p.ops[pc];
  int a = i.a, end = pc + 1 + i.bx;
  if (a + 2 >= 256 || end >= p.count || (active >= 0 && end >= loops[active].end)) return false;
  const auto &latch = p.ops[end];
  if (StringView(latch.name) != "FORLOOP" || latch.a != a || latch.bx != i.bx + 1) return false;
  if (r[a].tag != Int || !r[a + 1].number() || r[a + 2].tag != Int) return false;
  auto *step = known(r[a + 2]);
  if (step ? !step->integer : !positive_index(r[a + 2], active)) return false;
  bool dynamic = !step || r[a + 1].tag == Float || !known(r[a]) || !known(r[a + 1]);
  if (!dynamic) {
    i64 first = known(r[a])->integer, last = known(r[a + 1])->integer, stride = known(r[a + 2])->integer;
    if (stride > 0 ? first > last : first < last) {
      pc = end;
      for (int j = a; j < 256; ++j)
        r[j] = {};
      return true;
    }

    u64 span = stride > 0 ? u64(last) - u64(first) : u64(first) - u64(last);
    u64 step = stride > 0 ? u64(stride) : 0 - u64(stride);
    if (span / step < 256) {
      if (active < 0 && span / step < u64(expansion_limit)) {
        ++expanded_loops;
        r[a] = integer(last);
        r[a + 1] = integer(stride);
        r[a + 2] = integer(first);
        return true;
      }
      retryable = true;
    }
  }
  if (active < 0 && !expansion_limit && !tasks.empty()) {
    Drive drive;
    if (resume_site(caller, p, pc, end, r, drive)) return fuse_resume(p, pc, end, r, active, dynamic, drive);
  }
  open_loop(p, pc, r, active, end, dynamic, false);
  return true;
}

void Plan::open_loop(const BCProto &p, int pc, Vec<Value> &r, int &active, int end, bool dynamic, bool iterator) {
  int a = p.ops[pc].a;
  int parent = active;
  active = int(loops.size());
  loops.push_back({a, end, int(steps.size()), r[a], r[a + 1], r[a + 2]});
  Loop &l = loops.back();
  l.may_skip = dynamic;
  l.parent = parent;
  l.local_base = int(tables.size());
  l.iterator = iterator;
  steps.push_back({BeginLoop, {Unknown, active}});
  for (int j = 0; j < a; j++) {
    l.before.push_back(r[j]);
    bool assigned = false;
    if (r[j].number() || r[j].tag == Table) {
      for (int k = pc + 1; k < end; k++) {
        const auto &op = p.ops[k];
        if (op.a <= j && j < bc_write_end(&p, &op)) {
          assigned = true;
          break;
        }
      }
    }
    if (assigned && r[j].tag == Table) open_record(l, j, r[j]);
    else if (assigned) r[j] = emit(Carry, r[j], {}, r[j].tag);
    l.header.push_back(r[j]);
  }
  open_fields(p, pc, end, l);
  for (int j = a; j < 256; j++)
    r[j] = {};
  r[a + 2] = {Int, l.index};
}

bool Plan::start_iterator(const BCProto &p, int &pc, Vec<Value> &r, int &active) {
  const auto &op = p.ops[pc];
  int a = op.a, end = pc + 2 + op.bx;
  if (a + 3 >= 256 || r[a].tag != Iterator || r[a + 3].tag != Nil || r[a + 2].tag != Int || !known(r[a + 2]) ||
      end >= p.count || StringView(p.ops[end - 1].name) != "TFORCALL" || StringView(p.ops[end].name) != "TFORLOOP" ||
      p.ops[end].bx != op.bx + 2 || p.ops[end - 1].a != a || p.ops[end].a != a)
    return false;
  int count = p.ops[end - 1].c;
  if (count < 1 || a + 3 + count > 256) return false;
  Value object = r[a + 1];
  if (object.tag != Table && object.tag != Args) return false;
  bool use_buffer = object.tag == Args || (buffer_id(object.id) >= 0 && !meta.count(object.id));
  if (!use_buffer || known(r[a + 2])->integer != 0) {
    if (active >= 0 || object.tag == Args) return false;
    std::swap(r[a + 2], r[a + 3]);
    pc += op.bx;
    return true;
  }
  Value upper;
  if (object.tag == Args) upper = emit(ArgCount, {}, {}, Int);
  else if (!sequence_size(object, upper)) return false;
  r[a] = integer(1);
  r[a + 1] = upper;
  r[a + 2] = r[a];
  open_loop(p, pc, r, active, end, !known(upper), true);
  Value index = r[a + 2];
  r[a + 3] = index;
  if (count >= 2) {
    if (object.tag == Args) r[a + 4] = emit(ArgAt, index, {}, TextPtr);
    else if (!array_access(active, object, index, r[a + 4], false)) return false;
  }
  for (int j = 2; j < count; j++)
    r[a + 3 + j] = literal({BC_NIL});
  return true;
}

bool Plan::advance_loop(const BCIns &i, int &pc, Vec<Value> &r) {
  int a = i.a;
  if (a + 2 >= 256 || i.bx > pc || i.bx == 0) return false;
  for (int j = a; j <= a + 2; j++)
    if (r[j].tag != Int || !known(r[j])) return false;
  i64 limit = known(r[a])->integer, stride = known(r[a + 1])->integer, n = known(r[a + 2])->integer;
  u64 distance = stride > 0 ? u64(limit) - u64(n) : u64(n) - u64(limit);
  u64 step = stride > 0 ? u64(stride) : 0 - u64(stride);
  if (!step) return false;
  if (distance >= step) {
    if (++backedges > 4096) return false;
    r[a + 2] = integer(i64(u64(n) + u64(stride)));
    pc -= i.bx;
  }
  return true;
}

bool Plan::end_loop(int pc, Vec<Value> &r, int &active) {
  if (active < 0) return false;
  Loop &l = loops[active];
  if (l.end != pc || r[l.base + 2].tag != Int || r[l.base + 2].id != l.index) return false;
  for (int j = 0; j < l.base; j++) {
    Value old = l.before[j];
    if (contains(l.replaced, j)) {
      if (!close_record(l, j, r[j])) return false;
    } else if (old.tag != r[j].tag || (!old.number() && old.id != r[j].id)) return false;
    if (old.number() && old.id == l.header[j].id && r[j].id != old.id) return false;
    l.back.push_back(r[j]);
  }
  for (int j = l.base; j < 256; j++)
    r[j] = {};
  steps.push_back({EndLoop, {Unknown, active}, l.subject});
  if (l.may_skip)
    for (int j = 0; j < l.base; ++j)
      if (r[j].number()) { r[j] = r[j].id == l.header[j].id ? l.before[j] : emit(Merge, l.before[j], r[j], r[j].tag); }
  for (auto &field : l.fields) {
    auto &value = tables[field.table].at(field.key);
    if (value.tag != field.before.tag) return false;
    field.back = value;
    if (value.id == field.header.id) value = field.before;
    else {
      ++carried_fields;
      if (l.may_skip) value = emit(Merge, field.before, value, value.tag);
    }
  }
  for (int id : l.initialize)
    buffers[id].filling = -1;
  for (int slot : l.builders)
    if (!finish_growing(slot)) return false;
  if (l.lines) steps.push_back({CloseLines, {Unknown, active}});
  if (tables.size() <= 128)
    for (int id = l.local_base; id < int(tables.size()); id++)
      ended_tables.insert(id);
  active = l.parent;
  return true;
}

}
