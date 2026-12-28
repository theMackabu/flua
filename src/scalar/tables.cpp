#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::read_input(Value object, int key, Value &dest) const {
  if (object.tag != Record) return false;
  for (auto &input : field_inputs) {
    if (input.source == object.id && input.key == key) {
      dest = input.value;
      return true;
    }
  }
  return false;
}

bool Plan::raw_field(Value object, Value key, Value &value, bool store, bool carried) {
  if (!store && object.tag == Args && key.tag == Int) {
    value = argument_at(key);
    return true;
  }
  if (!store && (object.tag == Env || object.tag == Math || object.tag == Coroutine || object.tag == Debug ||
                 object.tag == TableLib || object.tag == StringLib || object.tag == Utf8Lib || object.tag == IoLib ||
                 object.tag == Stdout || object.tag == Stdin || object.text()))
    return builtin(object, key, value);
  if (object.tag != Table || (store && (value.tag == OptionalInt || value.optional_text()))) return false;
  if (dictionaries.count(object.id) || growing_id(object.id) >= 0) return false;
  ordinary_tables.insert(object.id);
  if ((store && value_records.count(object.id)) ||
      (key.tag == Table && (value_records.count(key.id) || row_views.count(key.id))))
    return false;
  if (external_object(object.id)) {
    if (store) return decline("A loop helper writes to an object from an outer scope.");
    if ((key.tag == Int || key.tag == Float) && buffer_id(object.id) < 0) observe(isolated_loop, object);
  }
  auto *k = known(key);
  if (key.tag == Float && k && k->number >= -0x1p63 && k->number < 0x1p63 && double(i64(k->number)) == k->number) {
    key = integer(i64(k->number));
    k = known(key);
  }
  if (key.tag == Int && k && k->integer > 0 && buffer_id(object.id) >= 0)
    return array_access(-1, object, key, value, store);
  String name;
  if (key.tag == Table || key.tag == Closure || key.tag == Thread || key.tag == Wrapper || key.tag == Pure ||
      key.tag == MathCall || key.tag == CellId)
    name = "@" + std::to_string(int(key.tag)) + ":" + std::to_string(key.id);
  else if (!k) return false;
  else if (key.tag == Float && k->number == k->number) {
    u64 bits;
    std::memcpy(&bits, &k->number, sizeof bits);
    name = "$" + std::to_string(bits);
  } else if (key.tag == Nil && !store) {
    value = literal({BC_NIL});
    return true;
  } else if (key.tag == Bytes) name = "." + String(k->bytes, k->length);
  else if (key.tag == Bool) name = k->integer ? "true" : "false";
  else if (key.tag == Int) name = "#" + std::to_string(k->integer);
  else return false;
  if (row_views.count(object.id)) return row_field(object.id, name, value, store);
  if (store && current_loop >= 0 && !carried && object.id < loops[current_loop].local_base)
    return decline("An untracked write would escape the loop.");
  auto &fields = tables[object.id];
  if (store) {
    if (value.tag == Unknown || value.tag == Env) return false;
    if (weak_modes.count(object.id) && !weak_entry(weak_modes.at(object.id), name, value)) return false;
    if (array_capacity.count(object.id) &&
        (key.tag != Int || !k || k->integer < 1 || k->integer > array_capacity.at(object.id)))
      array_capacity.erase(object.id);
    if (name == ".__mode" || (name == ".__gc" && value.tag != Nil))
      for (const auto &pair : meta)
        if (pair.second == object.id) return false;
    fields[name] = value;
  } else {
    auto it = fields.find(name);
    value = it == fields.end() ? literal({BC_NIL}) : it->second;
  }
  return true;
}

}
