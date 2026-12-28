#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::weak_entry(int mode, const String &key, Value value) {
  if (value.tag == Nil) return true;
  bool reference = (mode & 2) && key[0] == '@';
  if ((mode & 1) && !value.scalar() && !value.text() && value.tag != Argument && value.tag != Predicate)
    reference = true;
  if (!reference) return true;
  observes_liveness = true;
  return true;
}

Value Plan::raw_method(Value object, const char *name) const {
  if (object.tag != Table) return {Nil};
  auto it = meta.find(object.id);
  if (it == meta.end()) return {Nil};
  const auto &fields = tables[it->second];
  auto field = fields.find(String(".") + name);
  return field == fields.end() ? Value{Nil} : field->second;
}

bool Plan::set_meta(Value object, Value mt, bool ignore_lock) {
  if (object.tag != Table || (!ignore_lock && raw_method(object, "__metatable").tag != Nil)) return false;
  if (dictionaries.count(object.id) || (mt.tag == Table && dictionaries.count(mt.id))) return false;
  if (row_views.count(object.id) || row_arrays.count(object.id) || (mt.tag == Table && row_views.count(mt.id)))
    return false;
  if (external_object(object.id) || value_records.count(object.id) || (mt.tag == Table && value_records.count(mt.id)))
    return false;
  if (mt.tag == Nil) {
    meta.erase(object.id);
    weak_modes.erase(object.id);
    return true;
  }
  if (mt.tag != Table) return false;
  auto &fields = tables[mt.id];
  if (isolated_loop >= 0 && (fields.count(".__gc") || fields.count(".__mode"))) return false;
  auto gc = fields.find(".__gc");
  if (gc != fields.end() && gc->second.tag != Nil) {
    if (closing_gc || gc->second.tag != Closure || finalizers.size() >= 256)
      return decline("A finalizer can run during collection or has a dynamic handler.");
    if (!contains(finalizers, object.id)) finalizers.push_back(object.id);
    observes_liveness = true;
  }
  auto weak = fields.find(".__mode");
  int mode = 0;
  if (weak != fields.end() && weak->second.tag != Nil) {
    if (weak->second.tag != Bytes) return false;
    auto *s = known(weak->second)->bytes;
    if (std::strchr(s, 'k')) mode |= 2;
    if (std::strchr(s, 'v')) mode |= 1;
  }
  if (mode) {
    for (auto &pair : tables[object.id])
      if (!weak_entry(mode, pair.first, pair.second)) return false;
    weak_modes[object.id] = mode;
    ++weak_tables;
  } else {
    weak_modes.erase(object.id);
  }
  meta[object.id] = mt.id;
  return true;
}

bool Plan::meta_result(Value method, Vec<Value> args, Value &dest, bool restricted, int thread) {
  if (!method_callable(method)) return false;
  ++meta_calls;
  Vec<Value> reg{method}, result;
  for (Value v : args)
    reg.push_back(v);
  if (restricted) {
    if (!loop_call(reg, 0, int(reg.size()), result, thread)) return false;
  } else if (!call(reg, 0, int(reg.size()), result, false, false, thread)) return false;
  if (suspended(thread)) return true;
  dest = result.empty() ? literal({BC_NIL}) : result[0];
  return true;
}

bool Plan::method_callable(Value method) const {
  auto *type = type_name(method.tag);
  return method.tag == Table || (type && StringView(type) == "function");
}

bool Plan::call_table(Value object, const Vec<Value> &regs, int first, int end, Vec<Value> &results, int thread) {
  Vec<Value> chain;
  while (object.tag == Table) {
    if (chain.size() >= 32 || chain.size() + size_t(end - first) >= 255) return false;
    chain.push_back(object);
    object = raw_method(object, "__call");
    ++meta_calls;
  }
  if (!method_callable(object)) return false;
  Vec<Value> args{object};
  for (size_t j = chain.size(); j > 0; j--)
    args.push_back(chain[j - 1]);
  for (int j = first; j < end; j++)
    args.push_back(regs[j]);
  return call(args, 0, int(args.size()), results, false, false, thread);
}

bool Plan::field(Value object, Value key, Value &value, bool store, bool restricted, int thread) {
  for (int depth = 0; depth < 32; depth++) {
    Value method = raw_method(object, store ? "__newindex" : "__index");
    if (method.tag == Nil) return raw_field(object, key, value, store);
    Value existing;
    if (!raw_field(object, key, existing, false) || existing.optional()) return false;
    if (existing.tag != Nil) {
      if (store) return raw_field(object, key, value, true);
      value = existing;
      return true;
    }
    if (method.tag == Table) {
      if (restricted && store) return decline("A table-valued __newindex redirects a write out of the current proof.");
      object = method;
      continue;
    }
    if (store) {
      Value ignored;
      return meta_result(method, {object, key, value}, ignored, restricted, thread);
    }
    return meta_result(method, {object, key}, value, restricted, thread);
  }
  return false;
}

bool Plan::meta_binary(const char *name, Value left, Value right, Value &dest, bool restricted, int thread) {
  if (!name || left.tag == Unknown || right.tag == Unknown) return false;
  if (left.text() || left.optional()) {
    if (StringView(name) != "__concat") return false;
  }
  Value method = raw_method(left, name);
  if (method.tag == Nil) method = raw_method(right, name);
  return meta_result(method, {left, right}, dest, restricted, thread);
}

bool Plan::meta_compare(StringView op, Value left, Value right, bool &answer, Value &dynamic, bool restricted,
                        int thread) {
  if (left.tag != Table && right.tag != Table) return comparison(op, left, right, answer);
  bool eq = op.starts_with("EQ");
  if (eq && ambiguous_identity(left, right)) return false;
  if (eq && (!table_type(left.tag) || !table_type(right.tag) || (left.tag == right.tag && left.id == right.id)))
    return comparison(op, left, right, answer);
  if (op == "GTI" || op == "GEI") std::swap(left, right);
  const char *name = eq ? "__eq" : (op.starts_with("LT") || op == "GTI") ? "__lt" : "__le";
  Value method = raw_method(left, name);
  if (method.tag == Nil) method = raw_method(right, name);
  if (method.tag == Nil) return comparison(op, left, right, answer);
  Value result;
  if (!meta_result(method, {left, right}, result, restricted, thread)) return false;
  if (suspended(thread)) return true;
  if (result.tag == Predicate) dynamic = result;
  else if (result.optional()) dynamic = predicate(Op::Ne, result, {});
  else if (result.tag == Unknown) return false;
  else answer = truth(result);
  return true;
}

bool Plan::concat_values(Vec<Value> &r, int base, int &count, bool restricted, int thread) {
  while (count > 1) {
    int end = base + count, first = end;
    while (first > base && (r[first - 1].text() || r[first - 1].number()))
      --first;
    if (end - first >= 2) {
      if (!concat(r, first, end - first, r[first])) return false;
      count = first - base + 1;
    } else {
      if (!meta_binary("__concat", r[end - 2], r[end - 1], r[end - 2], restricted, thread)) return false;
      --count;
      if (suspended(thread)) break;
    }
  }
  return true;
}

bool Plan::meta_builtin(Tag fn, const Vec<Value> &r, int a, int end, Vec<Value> &returns, bool restricted) {
  int n = end - a - 1;
  if (n < 1) return false;
  Value x = r[a + 1], v;
  if (fn == Assert) {
    if (x.tag == Unknown || x.optional() || x.tag == Predicate || x.tag == Rest || !truth(x)) return false;
    for (int j = a + 1; j < end; j++)
      returns.push_back(r[j]);
    return true;
  }
  if (fn == SetMeta && !restricted && n == 2) {
    if (!set_meta(x, r[a + 2])) return false;
    v = x;
  } else if (fn == GetMeta && n == 1 && x.tag == Table) {
    Value lock = raw_method(x, "__metatable");
    if (lock.optional()) return false;
    if (lock.tag != Nil) v = lock;
    else if (meta.count(x.id)) v = {Table, meta.at(x.id)};
    else v = literal({BC_NIL});
  } else if (fn == RawGet && n == 2 && x.tag == Table && !restricted) {
    if (!raw_field(x, r[a + 2], v, false)) return false;
  } else if (fn == RawSet && !restricted && n == 3 && x.tag == Table) {
    v = r[a + 3];
    if (!raw_field(x, r[a + 2], v, true)) return false;
    v = x;
  } else if (fn == RawEqual && n == 2) {
    bool equal;
    if (!comparison("EQ", x, r[a + 2], equal)) return false;
    v = boolean(equal);
  } else if (fn == RawLen && n == 1 && (!restricted || x.text())) {
    if (x.tag == Table && external_object(x.id) && buffer_id(x.id) < 0) observe(isolated_loop, x);
    if (x.tag == Bytes) v = integer(known(x)->length);
    else if (x.text()) v = emit(TextLength, x, {}, Int);
    else {
      if (!sequence_size(x, v)) return false;
    }
  } else return false;
  returns.push_back(v);
  return true;
}

bool Plan::stringify_object(Value object, Value &dest, bool restricted) {
  ++nonyielding;
  bool ok = meta_result(raw_method(object, "__tostring"), {object}, dest, restricted) && dest.text();
  --nonyielding;
  return ok;
}

}
