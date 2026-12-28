#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::move_buffer(int from, Value to, i64 first, Value last, i64 dest) {
  if (first < 1 || dest < 1 || last.tag != Int || isolated_loop >= 0 || ended_tables.count(to.id) ||
      dictionaries.count(to.id) || value_records.count(to.id))
    return false;
  if (known(last) && known(last)->integer < first) return true;
  auto &src = buffers[from];
  if (src.filling >= 0) return false;
  i64 gap;
  if (!upper_gap(last, -1, src, gap) || gap < 0 || dest - first > gap) return false;
  int target = buffer_id(to.id);
  if (target < 0) {
    if (first != 1 || dest != 1 || gap || !tables[to.id].empty()) return false;
    Buffer copy{to.id, src.length, src.tag, false};
    copy.bound = src.bound;
    target = int(buffers.size());
    if (!add_buffer(std::move(copy), -1)) return false;
  } else {
    auto &dst = buffers[target];
    if (dst.tag != src.tag || dst.filling >= 0 || dst.length != src.length || dst.bound.id != src.bound.id)
      return false;
  }
  steps.push_back({MoveArray, {Unknown, int(moves.size())}, last});
  steps.back().buffer = from;
  steps.back().destination = target;
  moves.push_back({first, dest});
  return true;
}

bool Plan::sort_order(Value cmp, bool &descending) const {
  descending = false;
  if (cmp.tag == Nil) return true;
  if (cmp.tag != Closure) return false;
  const auto &p = program->protos[closures[cmp.id].proto];
  if (p.vararg || p.params != 2 || p.upvalues || p.count != 6) return false;
  const auto *o = p.ops;
  if (StringView(o[0].name) != "LT" || !o[0].k || o[0].a + o[0].b != 1 || StringView(o[1].name) != "JMP" ||
      o[1].sj != 1 || StringView(o[2].name) != "LFALSESKIP" || StringView(o[3].name) != "LOADTRUE" ||
      StringView(o[4].name) != "RETURN1" || o[2].a != o[3].a || o[3].a != o[4].a)
    return false;
  descending = o[0].a == 1;
  return true;
}

bool Plan::table_builtin(Tag fn, const Vec<Value> &r, int a, int end, Vec<Value> &result) {
  int n = end - a - 1;
  for (int j = a + 1; j < end; ++j)
    if (r[j].tag == Table && dictionaries.count(r[j].id)) return false;
  auto arg = [&](int j) { return r[a + j]; };
  auto number = [&](int j, i64 &target, bool optional = false) {
    if (optional && (j > n || arg(j).tag == Nil)) return true;
    if (j > n || arg(j).tag != Int || !known(arg(j))) return false;
    target = known(arg(j))->integer;
    return true;
  };
  if (fn == Pack || fn == Create) {
    i64 seq = n;
    if (fn == Create) {
      i64 rest = 0;
      if (!number(1, seq) || !number(2, rest, true) || seq < 0 || rest < 0 || seq > 65536 || rest > 65536) return false;
    }
    Value t{Table, int(tables.size())};
    tables.emplace_back();
    if (seq > 0) array_capacity[t.id] = int(seq);
    if (fn == Pack) {
      tables[t.id][".n"] = integer(n);
      for (int j = 1; j <= n; j++) {
        Value item = arg(j);
        if (!raw_field(t, integer(j), item, true)) return false;
      }
    }
    result.push_back(t);
    return true;
  }
  if (!n || arg(1).tag != Table || meta.count(arg(1).id) || row_views.count(arg(1).id) || row_arrays.count(arg(1).id))
    return false;
  Value t = arg(1);
  auto get = [&](i64 key, Value &v) { return raw_field(t, integer(key), v, false); };
  auto put = [&](i64 key, Value v) { return raw_field(t, integer(key), v, true); };
  if (fn == Move) {
    i64 first, last, dest;
    if (!number(2, first) || !number(4, dest)) return false;
    Value to = n < 5 || arg(5).tag == Nil ? t : arg(5);
    if (to.tag != Table || meta.count(to.id) || row_views.count(to.id) || row_arrays.count(to.id)) return false;
    int from = buffer_id(t.id);
    if (from >= 0 && move_buffer(from, to, first, arg(3), dest)) {
      result.push_back(to);
      return true;
    }
    if (!number(3, last)) return false;
    if (first <= last) {
      u64 span = u64(last) - u64(first);
      if (span > 1023 || dest > 0x7fffffffffffffffLL - i64(span)) return false;
      Vec<Value> temp;
      for (i64 k = 0; k <= i64(span); k++) {
        Value item;
        if (!get(first + k, item)) return false;
        temp.push_back(item);
      }
      for (i64 k = 0; k <= i64(span); k++)
        if (!raw_field(to, integer(dest + k), temp[k], true)) return false;
    }
    result.push_back(to);
    return true;
  }
  int len = length(t);
  if (fn == Unpack || fn == Concat) {
    i64 first = 1, last = len;
    int off = fn == Unpack ? 2 : 3;
    Value separator;
    if (fn == Concat) {
      if (n < 2 || arg(2).tag == Nil) separator = bytes("");
      else if (!as_text(arg(2), separator)) return false;
      if (!separator.text()) return false;
      int id = buffer_id(t.id);
      if (id >= 0 && n <= 2 && buffers[id].filling < 0) {
        if (buffers[id].tag == Predicate) return false;
        result.push_back(text_op(JoinArray, separator, {}, {}));
        steps.back().buffer = id;
        return true;
      }
    }
    if (!number(off, first, true) || !number(off + 1, last, true) || (len < 0 && (n <= off || arg(off + 1).tag == Nil)))
      return false;
    Vec<Value> parts;
    if (first <= last) {
      u64 span = u64(last) - u64(first);
      if (span > (fn == Unpack ? 254u : 1023u)) return false;
      for (i64 k = 0; k <= i64(span); k++) {
        Value v;
        if (!get(first + k, v)) return false;
        if (fn == Unpack) result.push_back(v);
        else {
          if (k) parts.push_back(separator);
          parts.push_back(v);
        }
      }
    }
    if (fn == Concat) {
      Value text;
      if (!concat(parts, 0, int(parts.size()), text)) return false;
      result.push_back(text);
      return true;
    }
    return true;
  }
  bool descending = false;
  if (fn == Sort) {
    if (!sort_order(n == 1 ? Value{Nil} : arg(2), descending)) return false;
    int id = buffer_id(t.id);
    if (id >= 0) {
      auto &data = buffers[id];
      if (data.filling >= 0 || data.tag != Int || isolated_loop >= 0 ||
          (data.dynamic() && !limit_input(data.bound, 0x7ffffffeLL)))
        return false;
      steps.push_back({SortArray, {Unknown, int(descending)}});
      steps.back().buffer = id;
      ++array_sorts;
      return true;
    }
  }
  if (len < 0 || len > 1024 || buffer_id(t.id) >= 0) return false;
  if (fn == Insert && (n == 2 || n == 3)) {
    i64 pos = len + 1;
    if (n == 3 && (!number(2, pos) || pos < 1 || pos > len + 1)) return false;
    for (int j = len; j >= pos; --j) {
      Value v;
      if (!get(j, v) || !put(j + 1, v)) return false;
    }
    return put(pos, arg(n));
  }
  if (fn == Remove) {
    i64 pos = len;
    if (!number(2, pos, true) || pos < 1 || pos > len) return false;
    Value v;
    if (!get(pos, v)) return false;
    result.push_back(v);
    for (int j = int(pos); j < len; ++j)
      if (!get(j + 1, v) || !put(j, v)) return false;
    return put(len, literal({BC_NIL}));
  }
  if (fn == Sort) {
    Vec<Value> items;
    for (int j = 1; j <= len; j++) {
      Value v;
      if (!get(j, v) || !known(v) || (v.tag != Bytes && v.tag != Int) || (j > 1 && items[0].tag != v.tag)) return false;
      items.push_back(v);
    }
    sort(items, [&](Value x, Value y) {
      if (descending) std::swap(x, y);
      auto *a = known(x);
      auto *b = known(y);
      return x.tag == Int ? a->integer < b->integer : StringView(a->bytes, a->length) < StringView(b->bytes, b->length);
    });
    for (int j = 1; j <= len; j++)
      if (!put(j, items[j - 1])) return false;
    return true;
  }
  return false;
}

}
