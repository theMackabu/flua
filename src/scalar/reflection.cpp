#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

Activation::~Activation() {
  top = previous;
}

Activation::Activation(Activation *&top, int id, const BCProto &p, Frame &frame, const Vec<Value> &args,
                       const CloseList &closing, const BCProto *caller)
    : top(top), previous(top), closure(id), proto(p), frame(frame), args(args), closing(closing) {
  top = this;
  if (!previous) {
    known = id == 0;
  } else if (caller == &previous->proto && previous->pc >= 0) {
    StringView op = caller->ops[previous->pc].name;
    if (op == "CALL" || op == "TAILCALL") {
      known = true;
      tail = op == "TAILCALL";
      parent = tail ? previous->parent : previous;
      if (!tail) {
        this->caller = caller;
        site = previous->pc;
      }
    }
  }
}

bool Plan::closure_info(Value f, StringView options, Vec<Value> &results, const FrameInfo *site) {
  if (options.find_first_not_of("flnSrtuL") != StringView::npos) return false;
  bool native = f.tag != Closure;
  if (native && f.tag != CoYield && f.tag != DebugInfo && f.tag != Print && f.tag != TypeOf && f.tag != ToNumber &&
      f.tag != ToString && f.tag != Collect && f.tag != Pure)
    return false;
  const BCProto *p = native ? nullptr : &program->protos[closures[f.id].proto];
  Value t{Table, int(tables.size())};
  tables.emplace_back();
  auto put = [&](const char *key, Value v) { tables[t.id][key] = v; };
  auto has = [&](char c) { return options.find(c) != StringView::npos; };
  if (native && has('S')) {
    put(".source", bytes("=[C]"));
    put(".short_src", bytes("[C]"));
    put(".linedefined", integer(-1));
    put(".lastlinedefined", integer(-1));
    put(".what", bytes("C"));
  } else if (has('S')) {
    BCDebug info = bc_debug(p);
    if (auto *source = known(closures[f.id].source)) bc_debug_source(&info, source->bytes);
    put(".source", bytes(StringView(info.source, info.length)));
    put(".short_src", bytes(info.short_source));
    put(".linedefined", integer(p->line));
    put(".lastlinedefined", integer(info.last_line));
    put(".what", bytes(p->line == 0 ? "main" : "Lua"));
  }
  if (has('u')) {
    put(".nups", integer(native ? 0 : p->upvalues));
    put(".nparams", integer(native ? 0 : p->params));
    put(".isvararg", boolean(native || p->vararg));
  }
  if (!native && has('L')) {
    Value lines{Table, int(tables.size())};
    tables.emplace_back();
    Value yes = boolean(true);
    for (int pc = p->vararg ? 1 : 0; pc < p->count; pc++) {
      if (p->ops[pc].line < 0) continue;
      if (--budget < 0) return false;
      tables[lines.id]["#" + std::to_string(p->ops[pc].line)] = yes;
    }
    put(".activelines", lines);
  }
  if (has('f')) put(".func", f);
  if (has('l')) put(".currentline", integer(site && !native ? p->ops[site->pc].line : -1));
  if (site && !site->known && (has('n') || has('t'))) return false;
  if (has('n')) {
    const char *name = nullptr, *kind = nullptr;
    if (site && site->caller && !site->tail) kind = bc_call_name(site->caller, site->site, &name);
    if (kind && name) put(".name", bytes(name));
    put(".namewhat", bytes(kind ? kind : ""));
  }
  if (has('r')) {
    put(".ntransfer", integer(0));
    put(".ftransfer", integer(0));
  }
  if (has('t')) {
    put(".istailcall", boolean(site && site->tail));
    put(".extraargs", integer(0));
  }
  for (auto &v : tables[t.id])
    if (v.second.tag == Unknown) return false;
  results.push_back(t);
  return true;
}

bool Plan::frame_local(int closure, int pc, const Vec<Value> &args, Vec<Value> &regs, const Vec<int> &open,
                       const CloseList &closing, bool store, i64 index, Value replacement, Vec<Value> &results) {
  auto &p = program->protos[closures[closure].proto];
  if (pc < 0 || pc >= p.count) return false;
  if (store)
    for (int j = 0; j < pc; j++) {
      auto &i = p.ops[j];
      StringView op = i.name;
      if ((op == "FORPREP" || op == "TFORPREP") && j + 2 + i.bx >= pc) return false;
    }
  if (index < 0) {
    if (store || closure == 0) return false;
    if (!bc_hidden_varargs(&p) || index < -(i64(args.size()) - p.params)) results.push_back(literal({BC_NIL}));
    else {
      results.push_back(bytes("(vararg)"));
      results.push_back(args[p.params - 1 - index]);
    }
    return true;
  }
  if (index == 0 || index > p.stack) {
    results.push_back(literal({BC_NIL}));
    return true;
  }
  int slot = int(index) - 1;
  auto *name = bc_frame_local(&p, int(index), pc);
  if (!name) {
    if (slot < p.ops[pc].a) return false;
    results.push_back(literal({BC_NIL}));
    return true;
  }
  if (name[0] == '(' || slot >= p.ops[pc].a) return false;
  Value &v = open[slot] >= 0 ? bindings[open[slot]].get() : regs[slot];
  if (v.tag == Unknown || v.tag == Env || v.tag == Rest) return false;
  results.push_back(bytes(name));
  if (store) {
    if (replacement.tag == Unknown || replacement.tag == Env || replacement.tag == Rest) return false;
    for (auto &pending : closing)
      if (pending.first == slot) return false;
    v = regs[slot] = replacement;
    ++local_writes;
  } else results.push_back(v);
  return true;
}

bool Plan::reflect(Tag fn, const Vec<Value> &r, int a, int end, Vec<Value> &results, const BCProto *caller) {
  int n = end - a - 1;
  if (!bundle || bundle->strip) return false;
  ++reflection_calls;
  if (fn == DebugHook && !n) {
    results.push_back(literal({BC_NIL}));
    return true;
  }
  if (!n) return false;
  Value f = r[a + 1];
  if (fn == DebugGetMeta && n == 1 && f.tag == Table) {
    results.push_back(meta.count(f.id) ? Value{Table, meta.at(f.id)} : literal({BC_NIL}));
    return true;
  }
  if (fn == DebugSetMeta && n == 2) {
    if (!set_meta(f, r[a + 2], true)) return false;
    results.push_back(f);
    return true;
  }
  bool inspect = fn == DebugInfo || fn == DebugLocal || fn == DebugSetLocal;
  Activation *site = nullptr;
  Paused *paused = nullptr;
  const FrameInfo *info = nullptr;
  FrameInfo c_frame;
  int thread = running;
  if (inspect && f.tag == Thread) {
    if (n < 2) return false;
    thread = f.id;
    --n;
    ++a;
    f = r[a + 1];
  }
  if (inspect && f.tag == Int && known(f)) {
    if (!live_frame || caller != &live_frame->proto || closing_gc || in_close) return false;
    auto level = known(f)->integer;
    if (level < 0 || level > 64) return false;
    ++frame_queries;
    if (thread != running) {
      if (thread < 0 || thread >= int(tasks.size()) || !suspended(thread)) return false;
      auto &stack = tasks[thread].frames;
      if (stack.empty()) return false;
      for (size_t j = 0; j < stack.size(); j++) {
        auto &saved = stack[j];
        if (saved.kind != Paused::CallSite || saved.id < 0 || saved.info.pc < 0) return false;
        const auto &source = program->protos[closures[saved.id].proto];
        const auto &op = source.ops[saved.info.pc];
        if (StringView(op.name) != "CALL" || op.a != saved.dest ||
            saved.registers[op.a].tag != (j == 0 ? CoYield : Closure))
          return false;
      }
      ++suspended_queries;
      if (level > int(stack.size())) {
        if (fn != DebugInfo) return false;
        results.push_back(literal({BC_NIL}));
        return true;
      }
      if (!level) {
        if (fn != DebugInfo) return false;
        f = {CoYield};
        c_frame.known = true;
        c_frame.caller = &program->protos[closures[stack[0].id].proto];
        c_frame.site = stack[0].info.pc;
        info = &c_frame;
      } else {
        paused = &stack[level - 1];
        info = &paused->info;
        f = {Closure, paused->id};
      }
    } else if (level == 0) {
      if (fn != DebugInfo) return false;
      f = {DebugInfo};
      c_frame.known = true;
      c_frame.caller = caller;
      c_frame.site = live_frame->pc;
      info = &c_frame;
    } else {
      site = live_frame;
      while (--level > 0 && site)
        site = site->parent;
      if (!site || site->pc < 0) return false;
      info = site;
      f = {Closure, site->closure};
    }
  }
  if (f.tag == Closure && closures[f.id].stripped) return false;
  if (fn == DebugInfo) {
    StringView opts = "flnSrtu";
    if (n >= 2 && r[a + 2].tag != Nil) {
      if (r[a + 2].tag != Bytes) return false;
      auto k = known(r[a + 2]);
      opts = StringView(k->bytes, k->length);
    }
    return closure_info(f, opts, results, info);
  }
  if (f.tag != Closure || n < 2 || r[a + 2].tag != Int || !known(r[a + 2])) return false;
  i64 idx = known(r[a + 2])->integer;
  if (site || paused) {
    bool store = fn == DebugSetLocal;
    if (idx < -65535 || idx > 65535 || n != (store ? 3 : 2)) return false;
    Value value = store ? r[a + 3] : Value{};
    if (site)
      return frame_local(site->closure, site->pc, site->args, site->frame.regs, site->frame.open, site->closing, store,
                         idx, value, results);
    return frame_local(paused->id, paused->info.pc, paused->args, paused->registers, paused->open, paused->closing,
                       store, idx, value, results);
  }
  if (idx < 1 || idx > 255) return false;
  const auto &p = program->protos[closures[f.id].proto];
  if (fn == DebugLocal && n == 2) {
    auto *name = bc_local_name(&p, int(idx));
    results.push_back(name ? bytes(name) : literal({BC_NIL}));
    return results.back().tag != Unknown;
  }
  if (idx > p.upvalues) {
    if (fn == DebugId) results.push_back(literal({BC_NIL}));
    return (fn == DebugUp && n == 2) || (fn == DebugSetUp && n == 3) || (fn == DebugId && n == 2);
  }
  auto &slot = closures[f.id].cells[idx - 1];
  Value &v = bindings[slot].get();
  if (v.tag == Env || v.tag == Unknown) return false;
  if (fn == DebugId && n == 2) {
    if (gc_operations) return false;
    saw_cell_id = true;
    results.push_back({CellId, slot});
    return true;
  }
  if (fn == DebugJoin && n == 4) {
    auto other = r[a + 3], j = r[a + 4];
    if (other.tag != Closure || j.tag != Int || !known(j)) return false;
    i64 k = known(j)->integer;
    auto &cells = closures[other.id].cells;
    if (k < 1 || k > int(cells.size())) return false;
    int target = cells[k - 1];
    if (bindings[target].get().tag == Env || bindings[target].get().tag == Unknown) return false;
    slot = target;
    return true;
  }
  if ((fn == DebugUp && n == 2) || (fn == DebugSetUp && n == 3)) {
    Value name = bytes(bc_upvalue_name(&p, int(idx)));
    if (name.tag == Unknown) return false;
    results.push_back(name);
    if (fn == DebugUp) results.push_back(v);
    else {
      auto replacement = r[a + 3];
      if (replacement.tag == Unknown || replacement.tag == Env || replacement.tag == Rest) return false;
      v = replacement;
    }
    return true;
  }
  return false;
}

}
