#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

static Value reference_key(const String &name) {
  if (name.empty() || name[0] != '@') return {Nil};
  char *end = nullptr;
  int kind = int(std::strtol(name.c_str() + 1, &end, 10));
  return {Tag(kind), int(std::strtol(end + 1, nullptr, 10))};
}

struct Reachability {
  Plan &plan;
  Vec<unsigned char> tables, closures, threads, wrappers;
  Vec<Value> work;
  Vec<Pair<Value, Value>> pending;

  explicit Reachability(Plan &plan)
      : plan(plan), tables(plan.tables.size()), closures(plan.closures.size()), threads(plan.tasks.size()),
        wrappers(plan.tasks.size()) {}

  bool marked(Value v) const {
    if (v.tag == Table) return tables[v.id];
    if (v.tag == Closure) return closures[v.id];
    if (v.tag == Thread) return v.id < 0 || threads[v.id];
    if (v.tag == Wrapper) return wrappers[v.id];
    return true;
  }

  bool mark(Value v) {
    if (v.tag == Unknown || v.tag == Scanner) return false;
    if (!marked(v)) {
      auto &seen = v.tag == Table ? tables : v.tag == Closure ? closures : v.tag == Thread ? threads : wrappers;
      seen[v.id] = 1;
      work.push_back(v);
    }
    return true;
  }

  bool stack(int id, const Vec<Value> &regs, const Vec<Value> &args, int end, const Vec<int> *open = nullptr) {
    if (end < 0 || end > int(regs.size()) || !mark({Closure, id})) return false;
    auto &p = plan.program->protos[plan.closures[id].proto];
    if (bc_hidden_varargs(&p))
      for (int j = p.params; j < int(args.size()); j++)
        if (!mark(args[j])) return false;
    for (int j = 0; j < end; j++) {
      if (--plan.budget < 0) return false;
      auto value = open && (*open)[j] >= 0 ? plan.bindings[(*open)[j]].get() : regs[j];
      if (!mark(value)) return false;
    }
    return true;
  }

  bool paused(const Vec<Paused> &frames, size_t first, Value callee) {
    for (size_t j = first; j < frames.size(); ++j) {
      auto &f = frames[j];
      if (f.kind != Paused::CallSite || f.dest < 0 || f.dest >= int(f.registers.size())) return false;
      Value at = f.registers[f.dest];
      if (at.tag != callee.tag || (at.tag == Closure && at.id != callee.id)) return false;
      if (!stack(f.id, f.registers, f.args, f.dest, &f.open)) return false;
      callee = {Closure, f.id};
    }
    return true;
  }

  bool thread(int index) {
    const auto &task = plan.tasks[index];
    if (task.phase == Task::Ready) return mark({Closure, task.closure});
    if (task.phase == Task::Finished) return true;
    if (task.phase == Task::Active) {
      for (auto *link = plan.resuming; link; link = link->previous)
        if (link->task == index) return true;
      return false;
    }
    if (task.phase != Task::Suspended || task.frames.empty()) return false;
    return paused(task.frames, 0, {CoYield});
  }

  bool trace(Value v) {
    if (--plan.budget < 0) return false;
    if (v.tag == Wrapper) return mark({Thread, v.id});
    if (v.tag == Thread) return thread(v.id);
    if (v.tag == Closure) {
      for (int slot : plan.closures[v.id].cells)
        if (!mark(plan.bindings[slot].get())) return false;
      return true;
    }
    int id = v.id;
    if (plan.meta.count(id) && !mark({Table, plan.meta.at(id)})) return false;
    int mode = plan.weak_modes.count(id) ? plan.weak_modes.at(id) : 0;
    for (const auto &[name, value] : plan.tables[id]) {
      if (--plan.budget < 0) return false;
      if (value.tag == Nil) continue;
      Value key = reference_key(name);
      if (!(mode & 2) && !mark(key)) return false;
      if (mode & 1) {
        if (value.tag == Scanner || value.tag == Unknown) return false;
        continue;
      }
      if (marked(key)) {
        if (!mark(value)) return false;
      } else pending.push_back({key, value});
    }
    return true;
  }

  bool converge() {
    do {
      while (!work.empty()) {
        Value v = work.back();
        work.pop_back();
        if (!trace(v)) return false;
      }
      size_t kept = 0;
      for (auto pair : pending) {
        if (--plan.budget < 0) return false;
        if (!marked(pair.first)) pending[kept++] = pair;
        else if (!mark(pair.second)) return false;
      }
      pending.resize(kept);
    } while (!work.empty());
    return true;
  }

  bool roots(const Vec<Value> &regs, int top) {
    auto *current = plan.live_frame;
    auto *link = plan.resuming;
    if (!current || &regs != &current->frame.regs) return false;
    for (;;) {
      if (!current->known || current->tail || !stack(current->closure, current->frame.regs, current->args, top))
        return false;
      if (!current->previous) {
        if (current->closure != 0 || link) return false;
        break;
      }
      if (link && current->previous == link->caller) {
        if (!paused(link->saved, link->next, {Closure, current->closure})) return false;
        current = link->caller;
        if (current->pc < 0) return false;
        const auto &site = current->proto.ops[current->pc];
        if (StringView(site.name) != "CALL") return false;
        auto fn = current->frame.regs[site.a];
        top = site.a + 1;
        if (fn.tag == CoResume) {
          if (top >= 256) return false;
          auto co = current->frame.regs[top++];
          if (co.tag != Thread || co.id != link->task) return false;
        } else if (fn.tag != Wrapper || fn.id != link->task) return false;
        link = link->previous;
        continue;
      }
      auto *parent = current->parent;
      if (parent != current->previous || current->site < 0 || current->site != parent->pc) return false;
      const auto &call = parent->proto.ops[parent->pc];
      if (StringView(call.name) != "CALL") return false;
      top = call.a;
      Value fn = parent->frame.regs[top];
      if (fn.tag != Closure || fn.id != current->closure) return false;
      current = parent;
    }
    for (auto &item : plan.loaded)
      if (!mark(item.second)) return false;
    return converge();
  }

  bool all_retained() {
    for (int id : plan.finalizers)
      if (!tables[id]) return false;
    for (auto &[id, mode] : plan.weak_modes) {
      for (auto &[name, value] : plan.tables[id]) {
        if (--plan.budget < 0) return false;
        if (value.tag == Nil) continue;
        if (value.tag == Scanner || value.tag == Unknown) return false;
        if (((mode & 1) && !marked(value)) || ((mode & 2) && !marked(reference_key(name)))) return false;
      }
    }
    return true;
  }

  bool clear(bool keys) {
    for (auto &[id, mode] : plan.weak_modes) {
      if (!tables[id]) continue;
      for (auto &[name, value] : plan.tables[id]) {
        if (--plan.budget < 0) return false;
        if (value.tag == Nil) continue;
        if (((mode & 1) && !marked(value)) || (keys && (mode & 2) && !marked(reference_key(name)))) {
          value = plan.literal({BC_NIL});
          ++plan.cleared_weak_entries;
        }
      }
    }
    return true;
  }
};

bool Plan::visible_roots() const {
  int boundaries = 0;
  for (auto *link = resuming; link; link = link->previous)
    ++boundaries;
  return protection == boundaries && !in_close && unwinding.empty() && value_records.empty() && layouts.empty();
}

bool Plan::collection_boundary(int id, const BCProto &p, int pc, const Vec<Value> &regs) {
  if (!gc_running || !observes_liveness || closing_gc) return true;
  if (!visible_roots()) return false;
  const auto &i = p.ops[pc];
  StringView op = i.name;
  if (op == "MOVE" || op == "LOADNIL" || op == "LOADK" || op == "LOADI" || op == "LOADF") return true;
  if (op == "GETTABUP" && i.b == p.env && bindings[closures[id].cells[i.b]].get().tag == Env) {
    auto k = bc_constant(&p, i.c);
    if (k.type == BC_STRING && StringView(k.bytes, k.length) == "collectgarbage") return true;
  }
  if (op == "CALL" && regs[i.a].tag == Collect && i.b) {
    if (i.b == 1 || regs[i.a + 1].tag == Nil) return true;
    auto *k = known(regs[i.a + 1]);
    if (k && k->type == BC_STRING && StringView(k->bytes, k->length) == "collect") return true;
  }
  if (op.starts_with("RETURN") && finalizers.empty()) return true;
  Reachability live(*this);
  if (!live.roots(regs, bc_locals(&p, pc)) || !live.all_retained()) return false;
  if (!id && op.starts_with("RETURN") && live_frame && live_frame->closing.empty()) rooted_shutdown = true;
  return true;
}

bool Plan::full_collection(const Vec<Value> &regs, int top, bool direct_call) {
  if (!direct_call || !visible_roots()) return false;
  Reachability live(*this);
  if (!live.roots(regs, top) || !live.clear(false)) return false;

  Vec<int> kept, pending;
  for (int id : finalizers)
    (live.tables[id] ? kept : pending).push_back(id);
  for (int id : pending)
    if (!live.mark({Table, id})) return false;
  if (!live.converge() || !live.clear(true)) return false;
  for (auto seen : live.threads)
    traced_threads += int(seen);
  for (auto *frame = live_frame; frame && frame->parent; frame = frame->parent)
    ++traced_callers;
  finalizers = std::move(kept);
  if (!run_finalizers(pending)) return false;
  ++traced_collections;
  collected_finalizers += int(pending.size());
  observes_liveness = !finalizers.empty();
  for (auto &[id, mode] : weak_modes) {
    if (id < int(live.tables.size()) && !live.tables[id]) continue;
    for (auto &[name, value] : tables[id])
      if (!weak_entry(mode, name, value)) return false;
  }
  return true;
}

}
