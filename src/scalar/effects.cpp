#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::collect(const Vec<Value> &r, int a, int end, Vec<Value> &returns, bool discarded, bool direct_call) {
  if (saw_cell_id || closing_gc) return false;
  StringView operation = "collect";
  if (a + 1 < end && r[a + 1].tag != Nil) {
    auto *text = known(r[a + 1]);
    if (!text || text->type != BC_STRING) return false;
    operation = StringView(text->bytes, text->length);
  }
  if (observes_liveness && operation == "collect") {
    if (!full_collection(r, end, direct_call)) return decline("This collection depends on unproven Lua roots.");
  } else if (observes_liveness && operation != "stop" && operation != "param" && operation != "isrunning" &&
             operation != "count")
    return decline("This collector operation can release weak references or invoke a finalizer.");
  if (operation == "param" && end > a + 2 && r[a + 2].tag == Bytes) {
    const auto *param = known(r[a + 2]);
    StringView name(param->bytes, param->length);
    constexpr StringView names[] = {"minormul", "majorminor", "minormajor", "pause", "stepmul", "stepsize"};
    int index = 0;
    while (index < 6 && name != names[index])
      ++index;
    if (index == 6) return false;
    int &current = gc_params[index];
    if (current < 0) current = bc_gc_value(index, -1, Ftl::arch_info.ptr_size);
    returns.push_back(integer(current));
    if (end > a + 3 && r[a + 3].tag != Nil) {
      auto *setting = known(r[a + 3]);
      if (!setting || setting->type != BC_INT) return false;
      int next = int(setting->integer);
      if (next >= 0) current = bc_gc_value(index, next, Ftl::arch_info.ptr_size);
    }
  } else if (discarded && (operation == "count" || operation == "step")) {
    if (operation == "step" && end > a + 2 && r[a + 2].tag != Nil && r[a + 2].tag != Int) return false;
    ++gc_operations;
    return true;
  } else if (operation == "isrunning") returns.push_back(boolean(gc_running));
  else if (operation == "incremental" || operation == "generational") {
    returns.push_back(bytes(generational ? "generational" : "incremental"));
    generational = operation == "generational";
  } else {
    if (operation == "stop") gc_running = false;
    else if (operation == "restart") gc_running = true;
    else if (operation != "collect") return false;
    returns.push_back(integer(0));
  }
  ++gc_operations;
  return returns[0].tag != Unknown;
}

bool Plan::run_finalizers(const Vec<int> &pending) {
  if (pending.empty()) return true;
  if (running >= 0) return false;
  closing_gc = true;
  ++nonyielding;
  for (size_t j = pending.size(); j > 0; --j) {
    Value object{Table, pending[j - 1]}, ignored;
    Value method = raw_method(object, "__gc");
    if (method.tag != Nil && !meta_result(method, {object}, ignored, false)) return false;
  }
  --nonyielding;
  closing_gc = false;
  return true;
}

void Plan::remember_closes(CloseList &closing) {
  while (!closing.empty()) {
    unwinding.push_back(closing.back().second);
    closing.pop_back();
  }
}

ErrorScope::~ErrorScope() {
  if (plan.raised) plan.remember_closes(closing);
}

bool Plan::finish_closes(Vec<Value> &pending, Value reason) {
  for (Value object : pending) {
    Value ignored;
    if (!meta_result(raw_method(object, "__close"), {object, reason}, ignored, false)) {
      raised = false;
      return false;
    }
  }
  return true;
}

bool Plan::raise(const Vec<Value> &r, int a, int end, const BCProto *caller, int line) {
  if (!protection || in_close) return false;
  Value error = a + 1 < end ? r[a + 1] : literal({BC_NIL});
  if (error.optional_text() || error.tag == Unknown || error.tag == Rest || error.tag == Env) return false;
  i64 level = 1;
  if (a + 2 < end && r[a + 2].tag != Nil) {
    auto *k = known(r[a + 2]);
    if (!k || k->type != BC_INT || k->integer < 0 || k->integer > 255) return false;
    level = k->integer;
  }
  if (level > 0 && (error.tag == TextPtr || error.tag == Owned || error.tag == Span || error.tag == Argument))
    return false;
  if (level > 0 && error.tag == Bytes) {
    if (!caller || level != 1 || !bundle || bundle->strip || script_loads) return false;
    if (line > 0) {
      auto info = bc_debug(caller);
      String message = String(info.short_source) + ":" + std::to_string(line) + ": ";
      if (!append(message, error)) return false;
      error = bytes(message);
      if (error.tag == Unknown) return false;
    }
  }
  raised = true;
  exception = error;
  return false;
}

bool Plan::normalize_error(Value &object) {
  if (object.tag == Unknown || object.tag == OptionalInt) return false;
  if (object.tag != Nil && !object.optional()) return true;
  Value message = bytes("<no error object>");
  if (message.tag != Bytes) return false;
  if (object.tag == Nil) object = message;
  else if (object.tag == Argument) object = emit(DefaultText, object, message, TextPtr);
  else object = default_capture(object, message);
  return true;
}

bool Plan::finish_protected(bool ok, Value handler, const Vec<Value> &reply, Vec<Value> &returns) {
  if (ok) {
    returns.push_back(boolean(true));
    for (Value v : reply)
      returns.push_back(v);
    return true;
  }
  if (!raised) return false;
  raised = false;
  Value object = exception;
  auto pending = std::move(unwinding);
  if (handler.tag == Closure && (object.text() || object.tag == Argument)) {
    bool memory;
    if (auto *message = known(object)) memory = StringView(message->bytes, message->length) == bc_memory_message();
    else if (!input_memory_error(object, memory))
      return decline("The error string can change whether Lua calls the message handler.");
    if (memory) handler = {Nil};
  }
  if (handler.tag == Closure) {
    Vec<Value> args{handler, object}, output;
    ++nonyielding;
    ok = call(args, 0, 2, output, false);
    --nonyielding;
    if (!ok) {
      raised = false;
      return false;
    }
    object = output.empty() ? literal({BC_NIL}) : output[0];
  }
  if (!normalize_error(object) || !finish_closes(pending, object)) return false;
  returns = {boolean(false), object};
  return true;
}

bool Plan::protected_call(bool extended, const Vec<Value> &r, int a, int end, Vec<Value> &returns, int thread) {
  int first = a + (extended ? 3 : 2);
  if (first > end || protection >= 24 || (extended && r[a + 2].tag != Closure)) return false;
  Value handler = extended ? r[a + 2] : Value{Nil};
  Vec<Value> actual{r[a + 1]}, reply;
  for (int j = first; j < end; ++j)
    actual.push_back(r[j]);
  ++protection;
  bool ok = call(actual, 0, int(actual.size()), reply, false, false, thread);
  --protection;
  if (ok && suspended(thread)) {
    if (tasks[thread].frames.size() >= 32) return false;
    Paused boundary{-1, 0, 0, 0, Paused::ProtectedCall};
    boundary.handler = handler;
    tasks[thread].frames.push_back(std::move(boundary));
    return true;
  }
  return finish_protected(ok, handler, reply, returns);
}

}
