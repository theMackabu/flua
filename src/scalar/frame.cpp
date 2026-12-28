#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::frame(int id, const Vec<Value> &args, Vec<Value> &results, int thread, const Vec<Value> *reply,
                 Paused *paused, const BCProto *caller, bool thread_entry) {
  int proto = closures[id].proto;
  const BCProto &p = program->protos[proto];
  if (isolated_loop >= 0 && !simple_helper(p)) return false;
  SaveLoop outer(current_loop, -1);
  if (int(args.size()) < p.params || (!p.vararg && int(args.size()) != p.params)) return false;
  Frame scope(bindings);
  CloseList closing;
  Activation activation(live_frame, id, p, scope, args, closing, caller);
  if (thread_entry) activation.known = true;
  if (paused) static_cast<FrameInfo &>(activation) = paused->info;
  ErrorScope errors{*this, closing};
  auto close = [&](int from) {
    scope.close(from);
    return close_values(closing, from);
  };
  auto &r = scope.regs;
  auto up = [&](int n) -> Value & { return bindings[closures[id].cells[n]].get(); };
  for (int j = 0; j < p.params; j++)
    r[j] = args[j];
  auto constant = [&](int i) { return literal(bc_constant(&p, i)); };
  Diamond branch;
  int top = -1, active = -1, first_pc = 0, open_search = -1;
  if (reply && !restore(*paused, scope, closing, *reply, first_pc, top)) return false;
  if (reply && paused->kind == Paused::Concat) {
    int count = paused->wanted;
    if (!concat_values(r, paused->dest, count, false, thread)) return false;
    if (suspended(thread)) return park(thread, id, args, scope, closing, first_pc, paused->dest, count, Paused::Concat);
  }
  for (int pc = first_pc; pc < p.count; pc++) {
    if (!branch.advance(*this, pc, r, top)) return false;
    activation.pc = pc;
    auto &i = p.ops[pc];
    stopped = &i;
    stopped_proto = proto;
    stopped_pc = pc;
    stop_reason = nullptr;
    --budget;
    if (exhausted()) return false;
    if (!collection_boundary(id, p, pc, r))
      return decline("Automatic collection may release a weak reference or run a finalizer.");
    StringView op = i.name;
    int a = i.a, b = i.b, c = i.c;
    if (open_search >= 0 && op != "CALL" && op != "TAILCALL") return false;
    if (top >= 0 && !((op == "CALL" || op == "TAILCALL" || op == "RETURN") && !b) && !(op == "SETLIST" && !i.vb))
      return false;
    if (op == "VARARGPREP" && !pc) {
      if (!id && p.vararg_table) return false;
      if (id && !varargs(p, args, r[p.params])) return false;
      continue;
    }
    bool restricted = branch.open() || active >= 0;
    if (branch.open() && (op == "TFORLOOP" || op == "LFALSESKIP" || op == "VARARG" || op == "TESTSET")) return false;
    if (op == "TFORCALL" && active >= 0 && loops[active].iterator) {
      if (branch.open() && (!loops[active].conditional || pc + 1 >= branch.stack.back().boundary())) return false;
      if (!end_loop(++pc, r, active)) return false;
      if (pc + 1 < p.count && StringView(p.ops[pc + 1].name) == "CLOSE" && p.ops[pc + 1].a == a) {
        if (!close(a)) return false;
        ++pc;
      }
      continue;
    }
    bool loop_body = active >= 0 && !branch.open();
    current_loop = loop_body || (op == "CALL" && r[a].tag == GMatch) ? active : -1;
    if (op == "GETTABLE" || op == "SETTABLE" || op == "GETFIELD" || op == "SETFIELD" || op == "GETTABUP" ||
        op == "SETTABUP") {
      bool store = op.starts_with("SET");
      bool upvalue = op == "GETTABUP" || op == "SETTABUP";
      int owner = store ? a : b;
      if (upvalue && owner >= p.upvalues) return false;
      Value target = upvalue ? up(owner) : r[owner];
      if (target.tag == Table) {
        if (op == "SETTABLE" && growing_id(target.id) >= 0) {
          Value item = i.k ? constant(c) : r[c];
          if (r[b].tag != Int || !append_element(growing_id(target.id), active, item, r[b])) return false;
          continue;
        }
        bool dynamic = op == "GETTABLE" || op == "SETTABLE";
        int name = store ? b : c;
        if (dictionaries.count(target.id) || (dynamic && r[name].text() && r[name].tag != Bytes)) {
          Value key = dynamic ? r[name] : constant(name);
          Value v = store ? (i.k ? constant(c) : r[c]) : Value{};
          if (!dictionary_access(target, key, v, store, p, pc, active)) return false;
          if (!store) r[a] = v;
          continue;
        }
      }
    }
    bool local_store = loop_body && r[a].tag == Table && r[a].id >= loops[active].local_base &&
                       (op == "SETFIELD" || op == "SETLIST" || op == "SETTABLE" || op == "SETI");
    bool row_store =
      (op == "SETFIELD" || op == "SETTABLE" || op == "SETI") && r[a].tag == Table && row_views.count(r[a].id);
    bool array_store = active >= 0 && !local_store && !row_store && (op == "SETTABLE" || op == "SETI");
    bool field_store = restricted && !local_store && (op == "SETFIELD" || op == "SETTABUP");
    if (array_store && branch.open()) {
      int buffer = r[a].tag == Table ? buffer_id(r[a].id) : -1;
      if (buffer < 0 || buffers[buffer].filling >= 0) return false;
    }
    if (field_store && active >= 0 && loops[active].conditional) return false;
    if (restricted && ((op.starts_with("SET") && !array_store && !local_store && !field_store && !row_store) ||
                       op.starts_with("RETURN") || (op == "NEWTABLE" && !loop_body) || op == "CLOSURE" ||
                       op == "CLOSE" || op == "TAILCALL" || (op.starts_with("TFOR") && op != "TFORPREP")))
      return false;
    if (i.loop_end && !restricted && top < 0 && numeric_region(p, pc, r)) continue;
    if (op == "JMP") {
      int dest = branch.local_exit(p, pc + 1 + i.sj);
      if (dest < 0 || dest >= p.count || (active >= 0 && dest > loops[active].end) ||
          (branch.open() && dest > branch.stack.back().boundary()))
        return false;
      if (dest <= pc && (restricted || ++backedges > 4096)) return false;
      pc = dest - 1;
    } else if (op == "TEST" || op == "TESTSET" || op == "EQ" || op == "EQI" || op == "EQK" || op == "LT" ||
               op == "LE" || op == "LTI" || op == "LEI" || op == "GTI" || op == "GEI") {
      if (pc + 1 >= p.count || StringView(p.ops[pc + 1].name) != "JMP") return false;
      bool cond;
      if (op == "TEST" || op == "TESTSET") {
        Value v = op == "TEST" ? r[a] : r[b];
        if (v.tag == Unknown) return false;
        if (v.tag == Predicate) {
          if (op != "TEST" || !branch.begin(*this, p, pc, r, Op::Ne, v, {})) return false;
          continue;
        }
        if (v.tag == OptionalInt) {
          auto fallback = integer_default(p, pc);
          if (fallback.tag == Int) {
            r[a] = emit(DictionaryDefault, v, fallback, Int);
            pc += 2;
          } else if (op != "TEST" || !branch.present(*this, p, pc, r, v)) return false;
          continue;
        }
        if (v.optional_text()) {
          if (i.k && p.ops[pc + 1].sj == 1 && pc + 2 < p.count && p.ops[pc + 2].a == a &&
              StringView(p.ops[pc + 2].name) == "LOADK") {
            auto fallback = constant(p.ops[pc + 2].bx);
            if (fallback.tag != Bytes) return false;
            r[a] = default_capture(v, fallback);
            pc += 2;
          } else if (op != "TEST" || !branch.present(*this, p, pc, r, v)) return false;
          continue;
        }
        if (v.tag == Argument) {
          int dest = pc + 2 + p.ops[pc + 1].sj;
          if (i.k && dest == pc + 3 && dest < p.count && StringView(p.ops[pc + 2].name) == "LOADK" &&
              p.ops[pc + 2].a == a) {
            Value fallback = constant(p.ops[pc + 2].bx);
            auto *k = known(fallback);
            if (fallback.tag != Bytes || StringView(k->bytes, k->length).find(char(0)) != StringView::npos)
              return false;
            r[a] = emit(DefaultText, v, fallback, TextPtr);
            pc += 2;
          } else if (op == "TEST") {
            if (!branch.begin(*this, p, pc, r, Op::Ne, v, {})) return false;
          } else return false;
          continue;
        }
        cond = truth(v);
        if (op == "TESTSET" && cond == bool(i.k)) r[a] = v;
      } else {
        Value y;
        if (op == "EQK") y = constant(b);
        else if (op.back() == 'I') {
          bool fp = r[a].tag == Float || (r[a].tag == Table && c);
          y = fp ? literal({BC_FLOAT, 0, double(b - 127)}) : integer(b - 127);
        } else y = r[b];
        Value decision;
        if (!meta_compare(op, r[a], y, cond, decision, restricted, thread)) {
          if (!compare_value(op, r[a], y, p, pc, r, branch)) return false;
          continue;
        }
        if (decision.tag == Predicate) {
          if (!use_predicate(decision, p, pc, r, branch)) return false;
          continue;
        }
      }
      if (suspended(thread)) {
        int jump = pc + 2 + p.ops[pc + 1].sj;
        return park(thread, id, args, scope, closing, pc + 2, jump, i.k, Paused::Test);
      }
      if (cond != bool(i.k)) ++pc;
    } else if (op == "NOT") {
      if (r[b].tag == Unknown) return false;
      if (r[b].tag == Predicate || r[b].optional()) r[a] = predicate(Op::Eq, r[b], {});
      else r[a] = boolean(!truth(r[b]));
    } else if (op == "LFALSESKIP") {
      r[a] = boolean(false);
      ++pc;
    } else if (op == "TFORPREP") {
      if (a + 3 >= 256) return false;
      if (branch.open() && (r[a].tag != Scanner || pc + i.bx + 2 >= branch.stack.back().boundary())) return false;
      if (!restricted && r[a].tag == Next && r[a + 1].tag == Table && dictionaries.count(r[a + 1].id)) {
        if (!start_dictionary(p, pc, r, active)) return false;
      } else if ((r[a].tag == Scanner || (!restricted && r[a].tag == Utf8Iterator)) && r[a + 3].tag == Nil) {
        if (!start_scan(p, pc, r, active)) return false;
        if (branch.open()) loops[active].conditional = true;
      } else if (!restricted && !expansion_limit && r[a].tag == Wrapper && r[a + 3].tag == Nil &&
                 generator_loop(r[a]) >= 0) {
        retryable = true;
        if (!fuse_generator(p, pc, r, active)) return false;
      } else if (r[a].tag == Iterator && r[a + 3].tag == Nil) {
        if (!start_iterator(p, pc, r, active)) return false;
      } else {
        if (restricted || pc + i.bx + 2 >= p.count || StringView(p.ops[pc + i.bx + 1].name) != "TFORCALL" ||
            StringView(p.ops[pc + i.bx + 2].name) != "TFORLOOP")
          return false;
        std::swap(r[a + 2], r[a + 3]);
        if (!register_close(closing, a + 2, r[a + 2])) return false;
        pc += i.bx;
      }
    } else if (op == "TFORCALL") {
      if (restricted || c < 1 || a + 3 + c > 256) return false;
      Vec<Value> returned;
      if (!call({r[a], r[a + 1], r[a + 3]}, 0, 3, returned, false, false, thread, &p, i.line)) return false;
      if (suspended(thread)) return park(thread, id, args, scope, closing, pc + 1, a + 3, c + 1, Paused::CallSite);
      for (int j = a + 3; j < 256; j++)
        r[j] = {};
      for (int j = 0; j < c; j++)
        r[a + 3 + j] = j < int(returned.size()) ? returned[j] : literal({BC_NIL});
    } else if (op == "TFORLOOP") {
      if (a + 3 >= 256 || r[a + 3].optional() || r[a + 3].tag == Unknown || i.bx > pc || !i.bx) return false;
      if (r[a + 3].tag != Nil) {
        if (++backedges > 4096) return false;
        pc -= i.bx;
      }
    } else if (op == "FORPREP") {
      if (branch.open() && (active < 0 || pc + 1 + i.bx >= branch.stack.back().boundary())) return false;
      int parent = active;
      if (!start_loop(id, p, pc, r, active)) return false;
      if (branch.open() && active != parent) loops[active].conditional = true;
    } else if (op == "FORLOOP") {
      if (branch.open() && (active < 0 || !loops[active].conditional)) return false;
      if (active < 0 && expansion_limit) {
        if (!advance_loop(i, pc, r)) return false;
      } else if (!end_loop(pc, r, active)) return false;
    } else if (op == "CONCAT") {
      if (!b || a + b > 256) return false;
      if (!concat_values(r, a, b, restricted, thread)) return false;
      if (suspended(thread)) return park(thread, id, args, scope, closing, pc + 1, a, b, Paused::Concat);
    } else if (op == "LEN" && r[b].tag == Args) {
      r[a] = emit(ArgCount, {}, {}, Int);
    } else if (op == "GETVARG" && id) {
      if (!get_vararg(p, args, r[c], r[a])) return false;
    } else if (op == "VARARG" && id) {
      if (!unpack_varargs(p, i, args, r, top)) return false;
    } else if (op == "VARARG" && !id && !i.k) {
      if (!c) {
        if (pc + 1 >= p.count || StringView(p.ops[pc + 1].name) != "CALL" || p.ops[pc + 1].b ||
            (r[p.ops[pc + 1].a].tag != Print && r[p.ops[pc + 1].a].tag != Select) || p.ops[pc + 1].a >= a)
          return false;
        r[a] = {Rest};
        top = a + 1;
      } else {
        if (a + c > 257) return false;
        for (int j = 0; j < c - 1; ++j)
          r[a + j] = argument_at(integer(j + 1));
      }
    } else if (op == "LEN" && r[b].tag == DictionaryKey) {
      r[a] = {Int, r[b].id};
    } else if (op == "LEN" && (r[b].tag == TextPtr || r[b].tag == Owned || r[b].tag == Span)) {
      r[a] = emit(TextLength, r[b], {}, Int);
    } else if (op == "LEN" && r[b].tag == Bytes) {
      r[a] = integer(known(r[b])->length);
    } else if (op == "LEN" && r[b].tag == Table) {
      Value handler = raw_method(r[b], "__len");
      if (handler.tag != Nil) {
        if (!meta_result(handler, {r[b], r[b]}, r[a], restricted, thread)) return false;
        if (suspended(thread)) return park(thread, id, args, scope, closing, pc + 1, a, 0, Paused::WriteValue);
        continue;
      }
      int builder = growing_id(r[b].id);
      if (builder < 0 && active >= 0 && pc + 1 < p.count) {
        const auto &next = p.ops[pc + 1];
        if (StringView(next.name) == "ADDI" && next.b == a && next.c == 128) builder = start_growing(active, r[b]);
      }
      if (builder >= 0) {
        if (active < 0 || isolated_loop >= 0) return false;
        r[a] = growing_size(builder, active);
        continue;
      }
      if (active >= 0 && buffer_id(r[b].id) < 0) observe(active, r[b]);
      if (external_object(r[b].id) && buffer_id(r[b].id) < 0) observe(isolated_loop, r[b]);
      if (!sequence_size(r[b], r[a])) return false;
    } else if (op == "MOVE") r[a] = r[b];
    else if (op == "LOADI") r[a] = integer(i.sbx);
    else if (op == "LOADF") r[a] = literal({BC_FLOAT, 0, double(i.sbx)});
    else if (op == "LOADK") r[a] = constant(i.bx);
    else if (op == "LOADFALSE" || op == "LOADTRUE") r[a] = literal({BC_BOOLEAN, op == "LOADTRUE"});
    else if (op == "LOADNIL") {
      if (a + b >= 256) return false;
      Value nil = literal({BC_NIL});
      for (int j = a; j <= a + b; ++j)
        r[j] = nil;
    } else if (op == "GETUPVAL") {
      if (b >= p.upvalues || up(b).tag == Env || up(b).tag == Unknown) return false;
      r[a] = up(b);
    } else if (op == "SETUPVAL") {
      if (b >= p.upvalues || up(b).tag == Env || r[a].tag == Unknown) return false;
      up(b) = r[a];
    } else if (op == "GETTABUP") {
      if (b >= p.upvalues) return false;
      if (up(b).tag == Record) {
        if (!read_input(up(b), c, r[a])) return false;
      } else if (!field(up(b), constant(c), r[a], false, restricted, thread)) return false;
    } else if (op == "SETTABUP") {
      Value value = i.k ? constant(c) : r[c];
      if (a >= p.upvalues) return false;
      if (field_store) {
        if (!branch.store(*this, active, up(a), constant(b), value)) return false;
      } else if (!field(up(a), constant(b), value, true, restricted, thread)) return false;
    } else if (op == "CLOSURE") {
      if (!capture(scope, id, bc_child(program, proto, i.bx), r[a])) return false;
    } else if (op == "TBC") {
      if (restricted || !register_close(closing, a, r[a])) return false;
    } else if (op == "CLOSE") {
      if (!close(a)) return false;
    } else if (op == "CALL" || op == "TAILCALL") {
      int end = b ? a + b : top;
      if (end <= a || end > 256 || (op == "CALL" && a + c > 257)) return false;
      stop_reason = call_reason(r, a, end, restricted);
      if (!isolated_operation(r[a].tag)) return false;
      Vec<Value> returned;
      if (op == "TAILCALL") {
        if (!closing.empty()) return false;
        if (i.k) scope.close(0);
      }
      if (open_search >= 0) {
        if (b || !consume_search(r, a, open_search, end, returned)) return false;
        open_search = -1;
      } else if (op == "CALL" && active >= 0 && r[a].tag == Insert && end == a + 3) {
        int slot = start_growing(active, r[a + 1]);
        if (!append_element(slot, active, r[a + 2], {})) return false;
      } else if (op == "CALL" && c > 1 && r[a].tag == Pure && r[a].id == bc_pure_id(0, "byte", 4) &&
                 checked_byte(r, a, end, returned)) {
      } else if (r[a].tag == Find || r[a].tag == Match) {
        if (!search_call(r, a, end, op == "CALL" ? c : 0, returned)) return false;
        if ((op == "TAILCALL" || !c) && returned.size() > 1) {
          if (op == "TAILCALL") return false;
          open_search = a;
        }
      } else if (op == "CALL" && r[a].tag == Collect && !restricted) {
        if (!collect(r, a, end, returned, c == 1, true)) return false;
      } else if (op == "CALL" && c == 1 && r[a].tag >= Write && r[a].tag <= FileFlush) {
        if (!write_stdout(r, a, end)) return false;
      } else if (!call(r, a, end, returned, restricted, active >= 0 && !branch.open(), thread, &p, i.line))
        return false;
      if (suspended(thread)) {
        if (restricted) return false;
        if (op == "TAILCALL") return closing.empty();
        return park(thread, id, args, scope, closing, pc + 1, a, c, Paused::CallSite);
      }
      if (op == "TAILCALL") {
        results = std::move(returned);
        return true;
      }
      int count = c ? c - 1 : int(returned.size());
      if (a + count > 256) return false;
      top = c ? -1 : a + count;
      for (int j = a; j < 256; ++j)
        r[j] = {};
      for (int j = 0; j < count; ++j)
        r[a + j] = j < int(returned.size()) ? returned[j] : literal({BC_NIL});
    } else if (op == "NEWTABLE") {
      if (++pc >= p.count || StringView(p.ops[pc].name) != "EXTRAARG") return false;
      r[a] = {Table, int(tables.size())};
      tables.emplace_back();
      if (i.vc && !i.k) array_capacity[r[a].id] = i.vc;
    } else if (op == "SETFIELD" || op == "SETI" || op == "SETTABLE") {
      Value key = op == "SETFIELD" ? constant(b) : op == "SETI" ? integer(b) : r[b];
      Value value = i.k ? constant(c) : r[c];
      if (field_store) {
        if (!branch.store(*this, active, r[a], key, value)) return false;
      } else if (array_store) {
        if (meta.count(r[a].id) || !array_access(active, r[a], key, value, true)) return false;
      } else if (!field(r[a], key, value, true, restricted, thread)) return false;
    } else if (op == "SETLIST") {
      int count = i.vb ? i.vb : top - a - 1;
      if (count < 0 || i.k || a + count >= 256) return false;
      top = -1;
      for (int j = 1; j <= count; j++)
        if (!raw_field(r[a], integer(i.vc + j), r[a + j], true)) return false;
    } else if (op == "SELF") {
      if (a + 1 >= 256) return false;
      Value receiver = r[b];
      if (!field(receiver, constant(c), r[a], false, restricted, thread)) return false;
      r[a + 1] = receiver;
    } else if (op == "GETFIELD" || op == "GETI" || op == "GETTABLE") {
      if (r[b].tag == Record) {
        if (op == "GETTABLE" || !read_input(r[b], op == "GETI" ? -2 - c : c, r[a])) return false;
        continue;
      }
      Value key = op == "GETFIELD" ? constant(c) : op == "GETI" ? integer(c) : r[c];
      if (r[b].tag == Table && active >= 0 && key.tag == Float) return false;
      if (r[b].tag == Table && active >= 0 && key.tag == Int && !row_views.count(r[b].id)) {
        if (meta.count(r[b].id)) return false;
        if (known(key) && buffer_id(r[b].id) < 0) {
          observe(active, r[b]);
          if (!field(r[b], key, r[a], false)) return false;
        } else if (!array_access(active, r[b], key, r[a], false)) return false;
      } else if (!field(r[b], key, r[a], false, restricted, thread)) return false;
    } else if (op == "UNM" || op == "BNOT") {
      if (!arithmetic(i, r[b], r[b], r[a]) &&
          !meta_binary(op == "UNM" ? "__unm" : "__bnot", r[b], r[b], r[a], restricted, thread))
        return false;
    } else if (op == "RETURN1" || op == "RETURN" || op == "RETURN0") {
      int end = op == "RETURN1" ? a + 1 : op == "RETURN0" ? a : b ? a + b - 1 : top;
      if (end < a || end > 256) return false;
      for (int j = a; j < end; j++) {
        if (r[j].tag == Unknown || r[j].tag == Env) return false;
        results.push_back(r[j]);
      }
      return close(0);
    } else if (pc + 1 < p.count && StringView(p.ops[pc + 1].name).starts_with("MMBIN")) {
      Value x = r[b], y = op.back() == 'I' ? integer(c - 127) : op.back() == 'K' ? constant(c) : r[c];
      if (op == "SHLI") std::swap(x, y);
      if (!arithmetic(i, x, y, r[a])) {
        const auto &mm = p.ops[pc + 1];
        StringView kind = mm.name;
        x = r[mm.a];
        y = kind == "MMBINI" ? integer(mm.b - 127) : kind == "MMBINK" ? constant(mm.b) : r[mm.b];
        if (mm.k) std::swap(x, y);
        if (!meta_binary(bc_event(mm.c), x, y, r[a], restricted, thread)) return false;
      }
      ++pc;
    } else return false;
    if (suspended(thread)) {
      auto how = op.starts_with("SET") ? Paused::Ignore : Paused::WriteValue;
      return park(thread, id, args, scope, closing, pc + 1, a, 0, how);
    }
  }
  return false;
}

}
