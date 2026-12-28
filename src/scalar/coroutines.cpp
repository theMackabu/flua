#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

ResumeBoundary::~ResumeBoundary() {
  top = previous;
}

ResumeBoundary::ResumeBoundary(ResumeBoundary *&top, Activation *caller, int task, const Vec<Paused> &saved)
    : top(top), previous(top), caller(caller), task(task), saved(saved) {
  top = this;
}

bool Plan::close_values(CloseList &list, int from) {
  while (!list.empty() && list.back().first >= from) {
    Value object = list.back().second, ignored;
    list.pop_back();
    if (!meta_result(raw_method(object, "__close"), {object, literal({BC_NIL})}, ignored, false)) return false;
  }
  return true;
}

bool Plan::resume(int index, Vec<Value> values, Vec<Value> &returns, bool wrap) {
  if (index < 0 || calling.size() >= 24) return false;
  auto phase = tasks[index].phase;
  if (phase == Task::Active) return false;
  if (phase == Task::LastYield) {
    auto &task = tasks[index];
    for (auto &[slot, value] : task.initial_captures)
      if (!same_bound(value, bindings[closures[task.closure].cells[slot]].get())) return false;
    for (size_t j = 0; j < task.initial_args.size(); ++j)
      if (j >= values.size() || !same_bound(values[j], task.initial_args[j])) return false;
    task.phase = Task::Finished;
    if (!wrap) returns.push_back(boolean(true));
    return true;
  }
  if (phase == Task::Finished || phase == Task::Failed) {
    if (wrap) return false;
    returns = {boolean(false), bytes("cannot resume dead coroutine")};
    return returns.back().tag != Unknown;
  }
  int previous = running;
  running = index;
  tasks[index].phase = Task::Active;
  auto saved = std::move(tasks[index].frames);
  ResumeBoundary boundary(resuming, live_frame, index, saved);
  bool ok = true;
  ++protection;
  if (phase == Task::Ready) {
    int id = tasks[index].closure;
    const auto &p = program->protos[closures[id].proto];
    while (int(values.size()) < p.params)
      values.push_back(literal({BC_NIL}));
    if (!p.vararg) values.resize(p.params);
    Vec<Value> output;
    calling.push_back(closures[id].proto);
    ok = frame(id, values, output, index, nullptr, nullptr, nullptr, true);
    calling.pop_back();
    values = std::move(output);
  } else {
    for (size_t n = 0; n < saved.size(); n++) {
      auto &f = saved[n];
      boundary.next = n + 1;
      Vec<Value> output;
      if (f.kind == Paused::ProtectedCall) {
        ok = finish_protected(ok, f.handler, values, output);
        if (!ok) break;
        values = std::move(output);
        continue;
      }
      if (!ok) {
        remember_closes(f.closing);
        continue;
      }
      calling.push_back(closures[f.id].proto);
      ok = frame(f.id, f.args, output, index, &values, &f);
      calling.pop_back();
      if (!ok) {
        if (raised) continue;
        break;
      }
      if (tasks[index].phase == Task::Suspended) {
        for (++n; n < saved.size(); n++)
          tasks[index].frames.push_back(std::move(saved[n]));
        break;
      }
      values = std::move(output);
    }
  }
  --protection;
  running = previous;
  if (!ok) {
    if (!raised) return false;
    raised = false;
    if (wrap || !normalize_error(exception)) return false;
    tasks[index].phase = Task::Failed;
    tasks[index].failure = exception;
    tasks[index].cleanup = std::move(unwinding);
    returns = {boolean(false), exception};
    return true;
  }
  if (tasks[index].phase == Task::Active) tasks[index].phase = Task::Finished;
  if (tasks[index].phase == Task::Suspended) values = std::move(tasks[index].yielded);
  if (!wrap) returns.push_back(boolean(true));
  for (auto v : values)
    returns.push_back(v);
  return true;
}

bool Plan::coroutine_call(Value fn, const Vec<Value> &reg, int a, int end, Vec<Value> &returns) {
  int n = end - a - 1;
  if (fn.tag == CoRunning && n == 0) {
    returns = {{Thread, running}, boolean(running < 0)};
    return true;
  }
  if (fn.tag == CoCreate || fn.tag == CoWrap) {
    if (n != 1 || reg[a + 1].tag != Closure || tasks.size() >= 256) return false;
    returns.push_back({fn.tag == CoCreate ? Thread : Wrapper, int(tasks.size())});
    tasks.push_back({reg[a + 1].id});
    return true;
  }
  if (fn.tag == Wrapper) return resume(fn.id, Vec<Value>(reg.begin() + a + 1, reg.begin() + end), returns, true);
  if (fn.tag == CoYieldable && n == 0 && !in_close && !nonyielding) {
    returns.push_back(boolean(running >= 0));
    return true;
  }
  if (n < 1 || reg[a + 1].tag != Thread) return false;
  int index = reg[a + 1].id;
  if (index >= int(tasks.size())) return false;
  if (fn.tag == CoResume) return resume(index, Vec<Value>(reg.begin() + a + 2, reg.begin() + end), returns, false);
  if (n != 1) return false;
  auto phase = index < 0 ? Task::Active : tasks[index].phase;
  if (fn.tag == CoStatus) {
    returns.push_back(bytes(index == running                                     ? "running"
                            : phase == Task::Active                              ? "normal"
                            : (phase == Task::Finished || phase == Task::Failed) ? "dead"
                                                                                 : "suspended"));
    return returns.back().tag != Unknown;
  }
  if (fn.tag == CoYieldable && !in_close && !nonyielding) {
    returns.push_back(boolean(index >= 0));
    return true;
  }
  if (fn.tag == CoClose && phase != Task::Active && !in_close) {
    if (phase == Task::Failed) {
      int previous = running;
      running = index;
      tasks[index].phase = Task::Active;
      in_close = true;
      auto cleanup = std::move(tasks[index].cleanup);
      bool ok = finish_closes(cleanup, tasks[index].failure);
      in_close = false;
      running = previous;
      tasks[index].phase = Task::Finished;
      returns = {boolean(false), tasks[index].failure};
      return ok;
    }
    int previous = running;
    running = index;
    in_close = true;
    tasks[index].phase = Task::Active;
    auto frames = std::move(tasks[index].frames);
    bool ok = true;
    for (auto &f : frames)
      if (!close_values(f.closing, 0)) {
        ok = false;
        break;
      }
    tasks[index].phase = Task::Finished;
    in_close = false;
    running = previous;
    returns.push_back(boolean(true));
    return ok;
  }
  return false;
}

bool Plan::suspended(int thread) const {
  return thread >= 0 && tasks[thread].phase == Task::Suspended;
}

bool Plan::park(int thread, int id, const Vec<Value> &args, Frame &scope, CloseList &closing, int pc, int dest,
                int wanted, Paused::ResumeAt kind) {
  if (thread < 0 || running != thread || in_close || tasks[thread].frames.size() >= 32) return false;
  tasks[thread].frames.push_back({id, pc, dest, wanted, kind, args, scope.regs, scope.open, std::move(closing)});
  if (live_frame && live_frame->closure == id) tasks[thread].frames.back().info = *live_frame;
  return true;
}

bool Plan::yield_values(int thread, const Vec<Value> &regs, int from, int end) {
  if (thread < 0 || thread != running || in_close || ++suspensions > 1024) return false;
  auto &task = tasks[thread];
  task.phase = Task::Suspended;
  task.yielded.clear();
  for (int k = from; k < end; k++) {
    auto v = regs[k];
    if (v.tag == Unknown || v.tag == Env || v.tag == Rest) return false;
    task.yielded.push_back(v);
  }
  return true;
}

bool Plan::restore(Paused &frame, Frame &scope, CloseList &closing, const Vec<Value> &reply, int &pc, int &top) {
  pc = frame.pc;
  scope.regs = std::move(frame.registers);
  scope.open = std::move(frame.open);
  closing = std::move(frame.closing);
  auto &regs = scope.regs;
  for (int j = 0; j < 256; j++)
    if (scope.open[j] >= 0) {
      auto &cell = bindings[scope.open[j]];
      regs[j] = cell.saved;
      cell.slot = &regs[j];
    }
  if (frame.kind == Paused::Ignore) return true;
  if (frame.kind == Paused::Concat) {
    if (frame.wanted < 1 || frame.dest < 0 || frame.dest + frame.wanted > 256) return false;
    regs[frame.dest + frame.wanted - 1] = reply.empty() ? literal({BC_NIL}) : reply[0];
    return true;
  }
  if (frame.kind == Paused::WriteValue) {
    regs[frame.dest] = reply.empty() ? literal({BC_NIL}) : reply[0];
    return true;
  }
  if (frame.kind == Paused::Test) {
    if (!reply.empty() && (reply[0].optional() || reply[0].tag == Predicate)) return false;
    if ((!reply.empty() && truth(reply[0])) == bool(frame.wanted)) pc = frame.dest;
    return true;
  }
  int wanted = frame.wanted ? frame.wanted - 1 : int(reply.size());
  if (frame.dest + wanted > 256) return false;
  top = frame.wanted ? -1 : frame.dest + wanted;
  for (int j = frame.dest; j < 256; j++)
    regs[j] = {};
  for (int j = 0; j < wanted; j++)
    regs[frame.dest + j] = j < int(reply.size()) ? reply[j] : literal({BC_NIL});
  return true;
}

}
