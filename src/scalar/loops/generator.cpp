#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

int Plan::generator_loop(Value wrapper) const {
  if (wrapper.id < 0 || wrapper.id >= int(tasks.size())) return -1;
  auto &task = tasks[wrapper.id];
  if (task.phase != Task::Ready) return -1;
  const auto &p = program->protos[closures[task.closure].proto];
  if (p.params > 2 || p.vararg || p.count > 128) return -1;
  for (int j = 0; j < p.count; j++) {
    if (StringView(p.ops[j].name) != "FORPREP") continue;
    int latch = j + 1 + p.ops[j].bx;
    if (latch + 2 != p.count || StringView(p.ops[latch].name) != "FORLOOP" || p.ops[latch].a != p.ops[j].a ||
        p.ops[latch].bx != p.ops[j].bx + 1 || StringView(p.ops[latch + 1].name) != "RETURN0")
      return -1;
    return j;
  }
  return -1;
}

bool Plan::producer_op(int id, const BCProto &p, int &pc, Vec<Value> &g, bool after) {
  const auto &i = p.ops[pc];
  int a = i.a, b = i.b, c = i.c;
  StringView op = i.name;
  if (--budget < 0) return false;
  if (op == "LOADI") g[a] = integer(i.sbx);
  else if (op == "LOADF") g[a] = literal({BC_FLOAT, 0, double(i.sbx)});
  else if (op == "LOADK") g[a] = literal(bc_constant(&p, i.bx));
  else if (op == "MOVE") g[a] = g[b];
  else if (op == "GETUPVAL" || op == "GETTABUP" || op == "GETFIELD") {
    if (after || (op != "GETFIELD" && b >= p.upvalues)) return false;
    Value object = op == "GETFIELD" ? g[b] : bindings[closures[id].cells[b]].get();
    if (op == "GETUPVAL") g[a] = object;
    else if ((object.tag != Env && object.tag != Coroutine) || !builtin(object, literal(bc_constant(&p, c)), g[a]))
      return false;
  } else if (op == "UNM" || op == "BNOT") {
    if (!g[b].number() || !arithmetic(i, g[b], g[b], g[a])) return false;
  } else if (Arithmetic::decode(op) != Arithmetic::Invalid && pc + 1 < p.count &&
             StringView(p.ops[pc + 1].name).starts_with("MMBIN")) {
    Value x = g[b], y = op.back() == 'I' ? integer(c - 127) : op.back() == 'K' ? literal(bc_constant(&p, c)) : g[c];
    if (op == "SHLI") std::swap(x, y);
    if (!x.number() || !y.number() || !arithmetic(i, x, y, g[a])) return false;
    ++pc;
  } else return false;
  return g[a].tag != Unknown;
}

bool Plan::fuse_generator(const BCProto &consumer, int pc, Vec<Value> &r, int &active) {
  const auto &start = consumer.ops[pc];
  int a = start.a, end = pc + 2 + start.bx;
  if (end >= consumer.count || StringView(consumer.ops[end - 1].name) != "TFORCALL" ||
      StringView(consumer.ops[end].name) != "TFORLOOP" || consumer.ops[end].bx != start.bx + 2 ||
      consumer.ops[end - 1].a != a || consumer.ops[end].a != a)
    return false;
  int wanted = consumer.ops[end - 1].c;
  if (!wanted || a + 3 + wanted > 256) return false;
  int prep = generator_loop(r[a]);
  auto &task = tasks[r[a].id];
  int id = task.closure;
  const auto &p = program->protos[closures[id].proto];
  int base = p.ops[prep].a;
  if (base + 2 >= 256) return false;
  Vec<Value> g(256);
  for (int j = 0; j < p.params; j++)
    g[j] = r[a + 1 + j];
  for (int j = 0; j < prep; j++)
    if (!producer_op(id, p, j, g, false)) return false;
  if (g[base].tag != Int || !g[base + 1].number() || g[base + 2].tag != Int || !known(g[base + 2]) ||
      !known(g[base + 2])->integer)
    return false;
  for (int j = 0; j < 3; j++)
    r[a + j] = g[base + j];
  open_loop(consumer, pc, r, active, end, true, true);
  if (!producer_body(id, p, prep, g, loops[active], r, a + 3, wanted)) return false;
  task.phase = Task::Finished;
  ++fused_generators;
  return true;
}

bool Plan::producer_body(int id, const BCProto &p, int prep, Vec<Value> &g, Loop &loop, Vec<Value> &r, int first,
                         int wanted) {
  int base = p.ops[prep].a;
  Vec<Value> carried(base);
  for (int j = prep + 1; j < p.count - 2; j++) {
    const auto &op = p.ops[j];
    if (StringView(op.name).starts_with("MMBIN")) continue;
    if (op.a >= base) {
      if (op.a <= base + 2) return false;
      continue;
    }
    if (carried[op.a].tag != Unknown) continue;
    auto &value = g[op.a];
    if (!value.number()) return false;
    carried[op.a] = value = emit(Carry, value, {}, value.tag);
  }
  for (int j = base; j < 256; j++)
    g[j] = {};
  g[base + 2] = r[loop.base + 2];
  bool yielded = false;
  for (int j = prep + 1; j < p.count - 2; j++) {
    auto &i = p.ops[j];
    if (StringView(i.name) != "CALL") {
      if (!producer_op(id, p, j, g, yielded)) return false;
      continue;
    }
    if (yielded || i.b < 2 || i.c != 1 || i.a + i.b > 256 || g[i.a].tag != CoYield) return false;
    for (int k = 0; k < wanted; k++) {
      Value v = k + 1 < i.b ? g[i.a + 1 + k] : literal({BC_NIL});
      if (!v.number() && !(k && v.tag == Nil)) return false;
      r[first + k] = v;
    }
    for (int k = i.a; k < 256; k++)
      g[k] = {};
    yielded = true;
  }
  if (!yielded) return false;
  for (int j = 0; j < base; j++)
    if (carried[j].tag != Unknown) {
      if (g[j].tag != carried[j].tag) return false;
      loop.producer_carries.push_back({carried[j], g[j]});
    }
  return true;
}

bool Plan::same_bound(Value left, Value right) const {
  if (left.tag != right.tag || left.tag == Unknown) return false;
  if (left.id == right.id) return true;
  if (!left.number() || !known(left) || !known(right)) return false;
  if (left.tag == Float) return std::memcmp(&known(left)->number, &known(right)->number, sizeof(double)) == 0;
  return known(left)->integer == known(right)->integer;
}

bool Plan::resume_site(int caller, const BCProto &p, int pc, int end, const Vec<Value> &regs, Drive &drive) {
  int base = p.ops[pc].a, dest = base + 3;
  Vec<Value> temp(regs);
  for (int j = base; j < 256; ++j)
    temp[j] = {};
  for (int j = pc + 1; j < end && j <= pc + 8; ++j) {
    const auto &i = p.ops[j];
    StringView op = i.name;
    if (i.a < dest) return false;
    if (op == "CALL") {
      if (i.a != dest || !i.b || i.c < 2 || dest + i.b > 256 || dest + i.c > 257) return false;
      bool status = temp[dest].tag == CoResume;
      if (status ? (i.b < 2 || temp[dest + 1].tag != Thread) : temp[dest].tag != Wrapper) return false;
      drive.thread = temp[dest + int(status)];
      drive.call = j;
      drive.status = status;
      for (int k = dest + 1 + int(status); k < dest + i.b; k++) {
        if (!temp[k].number()) return false;
        drive.args.push_back(temp[k]);
      }
      return true;
    }
    if (op == "MOVE") temp[i.a] = temp[i.b];
    else if (op == "GETUPVAL" && i.b < p.upvalues) temp[i.a] = bindings[closures[caller].cells[i.b]].get();
    else if (op == "GETTABUP" || op == "GETFIELD") {
      if (op == "GETTABUP" && i.b >= p.upvalues) return false;
      Value table = op == "GETFIELD" ? temp[i.b] : bindings[closures[caller].cells[i.b]].get();
      auto k = bc_constant(&p, i.c);
      if (k.type != BC_STRING) return false;
      StringView key(k.bytes, k.length);
      if (table.tag == Env && key == "coroutine") temp[i.a] = {Coroutine};
      else if (table.tag == Coroutine && key == "resume") temp[i.a] = {CoResume};
      else return false;
    } else return false;
  }
  return false;
}

bool Plan::fuse_resume(const BCProto &consumer, int &pc, int end, Vec<Value> &r, int &active, bool dynamic,
                       const Drive &drive) {
  int prep = generator_loop(drive.thread);
  if (prep < 0) return false;
  auto &task = tasks[drive.thread.id];
  int id = task.closure;
  const auto &p = program->protos[closures[id].proto];
  int base = p.ops[prep].a, loop_base = consumer.ops[pc].a;
  if (base + 2 >= 256 || p.params != int(drive.args.size())) return false;
  Vec<Value> g(256);
  for (int j = 0; j < p.params; j++)
    g[j] = drive.args[j];
  if (dynamic) task.initial_args = drive.args;
  for (int j = 0; j < prep; ++j) {
    const auto &i = p.ops[j];
    if (!producer_op(id, p, j, g, false)) return false;
    if (dynamic && (StringView(i.name) == "GETUPVAL" || StringView(i.name) == "GETTABUP"))
      task.initial_captures.push_back({i.b, bindings[closures[id].cells[i.b]].get()});
  }
  for (int j = 0; j < 3; ++j)
    if (!same_bound(g[base + j], r[loop_base + j]))
      return decline("The coroutine producer and its consumer have different bounds.");
  open_loop(consumer, pc, r, active, end, dynamic, false);
  int first = loop_base + 3, wanted = consumer.ops[drive.call].c - 1;
  if (!producer_body(id, p, prep, g, loops[active], r, first + int(drive.status), wanted - int(drive.status)))
    return false;
  if (drive.status) r[first] = boolean(true);
  pc = drive.call;
  task.phase = Task::LastYield;
  ++fused_generators;
  ++fused_resumes;
  return true;
}

}
