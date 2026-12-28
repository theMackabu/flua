#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::register_close(CloseList &closing, int slot, Value value) {
  if (value.optional() || value.tag == Predicate || value.tag == Unknown) return false;
  if (truth(value)) {
    if (!method_callable(raw_method(value, "__close"))) return false;
    closing.push_back({slot, value});
  }
  return true;
}

bool Plan::next_pair(Value table, Value previous, Vec<Value> &results) {
  if (table.tag == Table && (dictionaries.count(table.id) || growing_id(table.id) >= 0)) return false;
  if (table.tag == Table) ordinary_tables.insert(table.id);
  if (table.tag != Table || buffer_id(table.id) >= 0 || row_views.count(table.id)) return false;
  int capacity = array_capacity.count(table.id) ? array_capacity.at(table.id) : 0;
  int after = 0;
  if (previous.tag == Int && known(previous)) {
    auto k = known(previous)->integer;
    if (k >= 1 && k <= capacity) after = int(k);
  }
  int best = capacity + 1;
  Value next, hash_key, hash_value;
  auto &fields = tables[table.id];
  if (fields.size() > 1024 || (budget -= int(fields.size())) < 0) return false;
  for (auto &pair : fields) {
    auto &name = pair.first;
    Value value = pair.second;
    if (value.tag == Nil) continue;
    if (value.tag == Unknown || value.optional()) return false;
    if (name[0] == '#') {
      i64 k = std::strtoll(name.c_str() + 1, nullptr, 10);
      if (k >= 1 && k <= capacity) {
        if (k > after && k < best) {
          best = int(k);
          next = value;
        }
        continue;
      }
      if (hash_key.tag != Unknown) return false;
      hash_key = integer(k);
    } else {
      if (hash_key.tag != Unknown) return false;
      if (name[0] == '.') hash_key = bytes(StringView(name).substr(1));
      else if (name == "true" || name == "false") hash_key = boolean(name == "true");
      else return false;
      if (hash_key.tag == Unknown) return false;
    }
    hash_value = value;
  }
  if (!after && previous.tag != Nil) {
    bool same = false;
    if (hash_key.tag == Unknown || !comparison("EQ", previous, hash_key, same) || !same) return false;
    results = {literal({BC_NIL})};
  } else if (best <= capacity) results = {integer(best), next};
  else if (hash_key.tag != Unknown) results = {hash_key, hash_value};
  else results = {literal({BC_NIL})};
  return true;
}

bool Plan::iterator_call(Tag fn, const Vec<Value> &regs, int a, int end, Vec<Value> &results, bool restricted,
                         int thread) {
  if (end <= a + 1 || restricted) return false;
  Value object = regs[a + 1];
  if (fn == Pairs) {
    if (object.tag != Table) return false;
    auto method = raw_method(object, "__pairs");
    if (method.tag == Nil) {
      results = {{Next}, object, literal({BC_NIL}), literal({BC_NIL})};
      return true;
    }
    if (!method_callable(method)) return false;
    ++meta_calls;
    if (!call({method, object}, 0, 2, results, false, false, thread) || suspended(thread)) return false;
    while (results.size() < 4)
      results.push_back(literal({BC_NIL}));
    results.resize(4);
    return true;
  }
  Value previous = end > a + 2 ? regs[a + 2] : literal({BC_NIL});
  if (fn == Next) return next_pair(object, previous, results);
  if (previous.tag != Int || !known(previous) || object.tag != Table) return false;
  Value key = integer(i64(u64(known(previous)->integer) + 1)), item;
  ++nonyielding;
  bool ok = field(object, key, item, false);
  --nonyielding;
  if (!ok || item.optional() || item.tag == Unknown) return false;
  if (item.tag == Nil) results = {item};
  else results = {key, item};
  return true;
}

}
