#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

int Plan::make_chunk(int proto) {
  return make_chunk(proto, {Env}, {}, false);
}

int Plan::make_chunk(int proto, Value env, Value source, bool stripped) {
  Lambda chunk{proto, {}};
  chunk.source = source;
  chunk.stripped = stripped;
  for (int i = 0; i < program->protos[proto].upvalues; i++) {
    chunk.cells.push_back(int(bindings.size()));
    bindings.push_back({nullptr, i == 0 ? env : literal({BC_NIL})});
  }
  closures.push_back(std::move(chunk));
  return int(closures.size()) - 1;
}

bool Plan::script_call(Tag fn, const Vec<Value> &r, int a, int end, Vec<Value> &results, int thread) {
  if (!bundle || !bundle->reuse_dumps || a + 1 >= end) return false;
  Value input = r[a + 1];
  if (fn == Dump) {
    if (input.tag != Closure || end > a + 3) return false;
    bool strip = bundle->strip || closures[input.id].stripped;
    if (end == a + 3) {
      Value flag = r[a + 2];
      if (flag.tag == Unknown || flag.optional() || flag.tag == Predicate) return false;
      strip |= truth(flag);
    }
    const auto &f = closures[input.id];
    if (!strip && f.source.tag != Unknown) return false;
    BCConstant data{};
    if (!bc_dump_proto(&program->protos[f.proto], strip, &data)) return false;
    auto text = bytes(StringView(data.bytes, data.length));
    std::free(const_cast<char *>(data.bytes));
    if (text.tag != Bytes) return false;
    dumped[text.id] = {f.proto, strip};
    results.push_back(text);
    return true;
  }
  if (input.tag != Bytes) return false;
  auto *k = known(input);
  String key(k->bytes, k->length);
  int proto = -1;
  const char *diagnostic = nullptr;
  Value source;
  bool binary = false, stripped = bundle->strip;
  int mode = fn == Load ? a + 3 : a + 2;
  if (fn == Load) {
    if (end > a + 2 && r[a + 2].tag != Nil && r[a + 2].tag != Bytes) return false;
    auto found = dumped.find(input.id);
    if (found != dumped.end()) {
      binary = true;
      proto = found->second.proto;
      stripped = found->second.stripped;
    } else {
      auto entry = bundle->literals.find(key);
      if (entry == bundle->literals.end()) return false;
      proto = bundle->units[entry->second].base;
      diagnostic = bundle->units[entry->second].diagnostic;
      source = end > a + 2 && r[a + 2].tag != Nil ? r[a + 2] : input;
    }
  } else {
    auto entry = bundle->files.find(key);
    if (entry == bundle->files.end()) return false;
    proto = bundle->units[entry->second].base;
    diagnostic = bundle->units[entry->second].diagnostic;
    source = bytes("@" + key);
    if (source.tag != Bytes) return false;
  }
  Value env{Env};
  if (fn != DoFile) {
    if (end > mode && r[mode].tag != Nil) {
      if (r[mode].tag != Bytes) return false;
      String accepted(known(r[mode])->bytes);
      if (accepted.find('B') != String::npos) return false;
      if (accepted.find(binary ? 'b' : 't') == String::npos) {
        String msg = "attempt to load a ";
        msg += binary ? "binary" : "text";
        msg += " chunk (mode is '" + accepted + "')";
        results = {literal({BC_NIL}), bytes(msg)};
        return results[1].tag == Bytes;
      }
    }
    if (end > mode + 1) env = r[mode + 1];
    if (env.tag == Unknown || env.tag == Rest) return false;
  }
  ++script_loads;
  if (diagnostic) {
    BCDebug info{};
    bc_debug_source(&info, known(source)->bytes);
    Value message = bytes(String(info.short_source) + diagnostic);
    if (message.tag != Bytes) return false;
    if (fn == DoFile) {
      if (protection && !in_close) {
        exception = message;
        raised = true;
      }
      return false;
    }
    results = {literal({BC_NIL}), message};
    return true;
  }
  Value body{Closure, make_chunk(proto, env, source, stripped)};
  if (fn == DoFile) return call({body}, 0, 1, results, false, false, thread);
  results.push_back(body);
  return true;
}

bool Plan::import_module(Value name, Vec<Value> &result) {
  if (!bundle || name.tag != Bytes) return false;
  auto *key = known(name);
  String module(key->bytes, key->length);
  if (module == "table") {
    result = {{TableLib}};
    return true;
  }
  if (module == "debug") {
    result = {{Debug}};
    return true;
  }
  if (module == "string") {
    result = {{StringLib}};
    return true;
  }
  if (module == "utf8") {
    result = {{Utf8Lib}};
    return true;
  }
  if (module == "coroutine") {
    result = {{Coroutine}};
    return true;
  }
  if (module == "math") {
    result = {{Math}};
    return true;
  }
  auto old = loaded.find(module);
  if (old != loaded.end()) {
    if (old->second.tag == Unknown) return false;
    if (truth(old->second)) {
      result = {old->second};
      return true;
    }
  }
  auto it = bundle->modules.find(module);
  if (it == bundle->modules.end() || calling.size() >= 24) return false;
  int root = bundle->units[it->second].base;
  loaded[module] = {};
  auto loader = bytes(":preload:");
  if (loader.tag != Bytes) return false;
  calling.push_back(root);
  Vec<Value> returned;
  ++nonyielding;
  bool ok = frame(make_chunk(root), {name, loader}, returned);
  --nonyielding;
  if (!ok) raised = false;
  calling.pop_back();
  if (!ok) return false;
  Value value = returned.empty() || returned[0].tag == Nil ? boolean(true) : returned[0];
  if (value.optional() || value.tag == Predicate || value.tag == Unknown) return false;
  loaded[module] = value;
  result = {value, loader};
  return true;
}

bool Plan::varargs(const BCProto &p, const Vec<Value> &args, Value &dest) {
  if (!p.vararg_table) {
    dest = literal({BC_NIL});
    return true;
  }
  dest = {Table, int(tables.size())};
  tables.emplace_back();
  auto &fields = tables[dest.id];
  int n = int(args.size()) - p.params;
  fields[".n"] = integer(n);
  for (int j = 1; j <= n; j++)
    fields["#" + std::to_string(j)] = args[p.params + j - 1];
  return true;
}

bool Plan::get_vararg(const BCProto &p, const Vec<Value> &args, Value key, Value &value) {
  auto *k = known(key);
  int n = int(args.size()) - p.params;
  if (!k) return false;
  if (key.tag == Int) {
    value = k->integer >= 1 && k->integer <= n ? args[p.params + int(k->integer) - 1] : literal({BC_NIL});
    return true;
  }
  if (key.tag == Bytes) {
    value = StringView(k->bytes, k->length) == "n" ? integer(n) : literal({BC_NIL});
    return true;
  }
  return false;
}

bool Plan::unpack_varargs(const BCProto &p, const BCIns &i, const Vec<Value> &args, Vec<Value> &r, int &top) {
  int n = int(args.size()) - p.params;
  Value object = r[i.b];
  if (i.k) {
    Value count;
    if (!field(object, bytes("n"), count, false) || count.tag != Int || !known(count)) return false;
    auto num = known(count)->integer;
    if (num < 0 || num > 255) return false;
    n = int(num);
  }
  int wanted = i.c ? i.c - 1 : n;
  if (i.a + wanted > 256) return false;
  if (!i.c) top = i.a + wanted;
  for (int j = 0; j < wanted; j++) {
    Value &item = r[i.a + j];
    if (j >= n) item = literal({BC_NIL});
    else if (i.k) {
      if (!field(object, integer(j + 1), item, false)) return false;
    } else item = args[p.params + j];
  }
  return true;
}

}
