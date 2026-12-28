#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

struct CallScope {
  int &depth;
  explicit CallScope(int &d) : depth(d) {
    ++depth;
  }
  ~CallScope() {
    --depth;
  }
};

bool Plan::call(const Vec<Value> &regs, int a, int end, Vec<Value> &results, bool restricted, bool in_loop, int thread,
                const BCProto *caller, int line) {
  if (call_depth >= 48 || --budget < 0) return false;
  CallScope depth(call_depth);
  Value fn = regs[a];
  if (!isolated_operation(fn.tag)) return false;
  if (restricted && in_loop && (fn.tag == Table || fn.tag == SetMeta || fn.tag == RawSet || fn.tag == RawGet))
    return loop_call(regs, a, end, results, thread);
  if (fn.tag == GSub) return substitute(regs, a, end, results);
  if (fn.tag == GMatch) return make_scan(regs, a, end, results);
  if (fn.tag == Lines || fn.tag == FileLines) return !restricted && make_lines(fn.tag, regs, a, end, results);
  if (fn.tag == Utf8Codes) {
    if (restricted || end < a + 2 || end > a + 3 || !regs[a + 1].text()) return false;
    if (end == a + 3 && (regs[a + 2].tag != Nil && (regs[a + 2].tag != Bool || truth(regs[a + 2])))) return false;
    if (!prove_utf8(regs[a + 1])) return false;
    results = {{Utf8Iterator}, regs[a + 1], integer(0)};
    return true;
  }
  if (fn.tag >= Load && fn.tag <= Dump) return !restricted && script_call(fn.tag, regs, a, end, results, thread);
  if (fn.tag == Pairs || fn.tag == Next || fn.tag == Iterator)
    return iterator_call(fn.tag, regs, a, end, results, restricted, thread);
  if (fn.tag >= DebugInfo && fn.tag <= DebugSetMeta)
    return !restricted && reflect(fn.tag, regs, a, end, results, caller);
  if (fn.tag >= Pack && fn.tag <= Sort) return !restricted && table_builtin(fn.tag, regs, a, end, results);
  if (fn.tag == Pure) return text_call(fn.id, regs, a + 1, end, results);
  if (fn.tag == Collect) return !restricted && collect(regs, a, end, results);
  if (fn.tag == Raise) return !restricted && raise(regs, a, end, caller, line);
  if (fn.tag == Assert && a + 1 < end && (regs[a + 1].tag == Nil || (regs[a + 1].tag == Bool && !truth(regs[a + 1])))) {
    Vec<Value> error{{Raise}, a + 2 < end ? regs[a + 2] : bytes("assertion failed!")};
    return !restricted && raise(error, 0, 2, caller, line);
  }
  if (fn.tag == CoYield) return !restricted && yield_values(thread, regs, a + 1, end);
  if (fn.tag == Protected || fn.tag == ExtendedProtected)
    return !restricted && protected_call(fn.tag == ExtendedProtected, regs, a, end, results, thread);
  if (fn.tag >= CoCreate && fn.tag <= Wrapper) return !restricted && coroutine_call(fn, regs, a, end, results);
  if (fn.tag >= Assert && fn.tag <= RawEqual) return meta_builtin(fn.tag, regs, a, end, results, restricted);
  if (fn.tag == Table) return !restricted && call_table(fn, regs, a + 1, end, results, thread);
  if (fn.tag == ToString && end == a + 2 && regs[a + 1].tag == Table) {
    Value text;
    if (!stringify_object(regs[a + 1], text, restricted)) return false;
    results.push_back(text);
    return true;
  }
  if (fn.tag == Print) {
    for (int i = a + 1; i < end; ++i) {
      if (regs[i].tag == Rest && i == end - 1) {
        steps.push_back({PrintRest, {Unknown, int(i > a + 1)}});
        continue;
      }
      Value v = regs[i];
      if (v.tag == Table && !stringify_object(v, v, restricted)) return false;
      if (!v.scalar() && !v.optional() && !v.text() && v.tag != Predicate) return false;
      if (i > a + 1) steps.push_back({Tab});
      steps.push_back({Output, v});
    }
    steps.push_back({Line});
    return true;
  }
  if (restricted && fn.tag == Require) return false;
  if (fn.tag == Require && end == a + 2) return import_module(regs[a + 1], results);
  if (fn.tag == Select && end >= a + 2) {
    Value key = regs[a + 1];
    auto *k = known(key);
    int count = end - a - 2;
    if (!k) return false;
    bool rest = count > 0 && regs[end - 1].tag == Rest;
    if (key.tag == Bytes && k->length && k->bytes[0] == '#') {
      if (rest) {
        Value size = emit(ArgCount, {}, {}, Int);
        if (count > 1 && !calculate(Arithmetic::Add, size, integer(count - 1), size)) return false;
        results.push_back(size);
      } else results.push_back(integer(count));
      return true;
    }
    if (rest || key.tag != Int || !k->integer || k->integer < -count) return false;
    if (k->integer > count) return true;
    int first = k->integer < 0 ? count + int(k->integer) : int(k->integer) - 1;
    for (int j = first; j < count; j++) {
      if (regs[a + 2 + j].tag == Unknown) return false;
      results.push_back(regs[a + 2 + j]);
    }
    return true;
  }
  if (fn.tag == MathCall && end >= a + 2 && end <= a + 3) {
    auto k = Arithmetic::Kind(fn.id);
    Value x = regs[a + 1], y = end == a + 3 ? regs[a + 2] : x, v;
    bool two = end == a + 3 && y.tag != Nil;
    if (k == Arithmetic::Rem && !two) return false;
    if (k == Arithmetic::Atan && !two) y = integer(1);
    if (k == Arithmetic::Log) {
      if (two) k = Arithmetic::LogBase;
      else y = x;
    }
    if (!calculate(k, x, y, v)) return false;
    results.push_back(v);
    return true;
  }
  if ((fn.tag == Minimum || fn.tag == Maximum) && end > a + 1) {
    Value choice = regs[a + 1];
    if (!choice.number()) return false;
    for (int j = a + 2; j < end; ++j) {
      Value v = regs[j];
      if (!v.number()) return false;
      if (known(choice) && known(v)) {
        int cmp = bc_compare(known(v), known(choice));
        if (cmp == (fn.tag == Minimum ? -1 : 1)) choice = v;
      } else if (!calculate(fn.tag == Minimum ? Arithmetic::Min : Arithmetic::Max, choice, v, choice)) return false;
    }
    results.push_back(choice);
    return true;
  }
  if (fn.tag == ToNumber && end == a + 3) {
    int radix = 0;
    if (regs[a + 2].tag != Nil) {
      auto *base = known(regs[a + 2]);
      if (!base || base->type != BC_INT || base->integer < 2 || base->integer > 36) return false;
      radix = int(base->integer);
    }
    Value number;
    if (!parse_number(regs[a + 1], false, number, radix)) return false;
    results.push_back(number);
    return true;
  }
  if (fn.tag == IPairs && end == a + 2 && (regs[a + 1].tag == Table || regs[a + 1].tag == Args)) {
    results = {{Iterator}, regs[a + 1], integer(0)};
    return true;
  }
  if (fn.tag != Closure) {
    Value value;
    if (end != a + 2 || !pure_call(fn.tag, regs[a + 1], value)) return false;
    results.push_back(value);
    return true;
  }
  int proto = closures[fn.id].proto;
  const auto &p = program->protos[proto];
  if (!p.vararg && p.params == 1 && end >= a + 2 && regs[a + 1].number()) {
    auto &n = functions[proto];
    if (n.steps.empty() && !n.analyze(p)) functions.erase(proto);
    else {
      Value arg = regs[a + 1];
      if (n.early && arg.tag != Int) return false;
      if (n.self >= 0) {
        Value bound = bindings[closures[fn.id].cells[n.self]].get();
        if (bound.tag != Closure || bound.id != fn.id || !limit_input(arg, 512)) return false;
      }
      results.push_back(emit(Invoke, {Closure, proto}, arg, arg.tag));
      return true;
    }
  }
  if (bundle && call_flow(fn.id, regs, a + 1, end, results)) return true;
  if (calling.size() >= 24) return false;
  bool local_record = false;
  if (restricted) {
    if (!in_loop) return false;
    if (bundle && simple_helper(p)) return loop_call(regs, a, end, results, thread);
    local_record = record_body(p);
    if (local_record) {
      for (int j = a + 1; j < end; ++j)
        if (!regs[j].number()) return false;
    } else if (!reduction(p, regs, a + 1, end)) return false;
  }
  for (int active : calling)
    if (active == proto) return false;
  for (int j = a + 1; j < end; ++j)
    if (regs[j].tag == Unknown || regs[j].tag == Env) return false;
  calling.push_back(proto);
  Vec<Value> args(regs.begin() + a + 1, regs.begin() + end);
  while (args.size() < size_t(p.params))
    args.push_back(literal({BC_NIL}));
  if (!p.vararg) args.resize(p.params);
  bool ok = frame(fn.id, args, results, thread, nullptr, nullptr, caller);
  calling.pop_back();
  if (local_record)
    for (auto v : results)
      if (!v.number()) return false;
  return ok;
}

}
