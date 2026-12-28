#include "flow/graph.h"
#include "ir/passes.h"

namespace Flua::AOT {

bool NumericFlow::Value::numeric() const {
  return kind == Integer || kind == Number;
}

int NumericFlow::field_slot(int index) const {
  return proto->stack + records.slots() + index;
}

int NumericFlow::state_size() const {
  return field_slot(field_state ? int(sources.size()) : 0);
}

bool NumericFlow::region() const {
  return exit >= 0;
}

NumericFlow::Value NumericFlow::integer(i64 n) {
  return {Integer, out ? out->b().constant(Ty::I64, n) : nullptr, n != 0};
}

NumericFlow::Value NumericFlow::boolean(bool value) {
  return {Boolean, out ? out->integer(value) : nullptr};
}

Ty NumericFlow::Value::type() const {
  return kind == Integer ? Ty::I64 : kind == Number ? Ty::F64 : kind == Boolean ? Ty::I32 : Ty::None;
}

NumericFlow::Value NumericFlow::lookup(int source) const {
  for (size_t j = 0; j < texts.size(); j++)
    if (texts[j] == source) return {StringData, nullptr, false, int(j)};
  for (auto call : callees)
    if (call.source == source) return {Function, nullptr, false, source};
  for (size_t j = 0; j < sources.size(); j++)
    if (sources[j].source == source) return sources[j].key == -1 ? args[j] : Value{Record, nullptr, false, source};
  return {};
}

NumericFlow::Value NumericFlow::real(double n) {
  Node *v = nullptr;
  if (out) {
    v = out->b().make(Op::FConst, Ty::F64);
    v->fimm = n;
  }
  return {Number, v, n != 0};
}

NumericFlow::Value NumericFlow::constant(int k, const BCProto *pool) {
  BCConstant x = bc_constant(pool ? pool : proto, k);
  if (x.type == BC_INT) return integer(x.integer);
  if (x.type == BC_FLOAT) return real(x.number);
  if (x.type == BC_BOOLEAN) return boolean(x.integer != 0);
  if (x.type == BC_NIL) return {Nil};
  return {};
}

NumericFlow::Value NumericFlow::floating(Value x) {
  return {Number, out ? Arithmetic::real(out->b(), x.node) : nullptr, x.nonzero};
}

bool NumericFlow::check_nonzero(Value v) {
  if (v.nonzero) return true;
  if (!guarded) return false;
  if (out) {
    if (!miss) miss = out->f.new_block();
    auto *ok = out->f.new_block();
    auto *iszero =
      v.kind == Integer ? out->b().cmp(Op::Eq, v.node, integer(0).node) : out->b().cmp(Op::FEq, v.node, real(0).node);
    out->b().branch(iszero, miss, ok);
    out->here = ok;
  }
  return true;
}

bool NumericFlow::calculate(Arithmetic::Kind k, Value x, Value y, Value &dest) {
  Ty ty = Arithmetic::result(k, x.type(), y.type());
  if (ty == Ty::None || (Arithmetic::checked(k, ty) && !check_nonzero(y))) return false;
  useful = true;
  bool nz = (k == Arithmetic::BitOr && (x.nonzero || y.nonzero)) ||
            ((k == Arithmetic::Neg || k == Arithmetic::Abs) && x.nonzero);
  dest = {ty == Ty::I64 ? Integer : Number, out ? Arithmetic::lower(*out, k, x.node, y.node) : nullptr, nz};
  return true;
}

bool NumericFlow::compare(StringView name, Value x, Value y, Node *&cond) {
  if (x.kind == Unknown || y.kind == Unknown || x.kind >= Function || y.kind >= Function) return false;
  bool eq = name.starts_with("EQ");
  if (!x.numeric() || !y.numeric()) {
    if (!eq) return false;
    if (x.kind != y.kind || x.kind == Nil) cond = boolean(x.kind == y.kind).node;
    else if (out) cond = out->b().cmp(Op::Eq, x.node, y.node);
    return true;
  }
  compares_mixed |= x.kind != y.kind;
  if (out) cond = Arithmetic::compare(*out, Arithmetic::relation(name), x.node, y.node);
  return true;
}

bool NumericFlow::transfer(int pc, State r) {
  if (pc == exit) return commit(r);
  const auto &i = proto->ops[pc];
  int a = i.a, b = i.b, c = i.c;
  StringView op = i.name;
  if (iterator >= 0 && (pc == entry || pc == exit - 2 || pc == exit - 1)) return iterate(pc, r);
  if (op == "CLOSE") return !region() && go(pc + 1, r);
  if (op == "LFALSESKIP") {
    r[a] = boolean(false);
    return go(pc + 2, r);
  }
  if (op == "LEN" && r[b].kind == StringData) {
    useful = true;
    r[a] = string_length(r[b]);
    return go(pc + 1, r);
  }
  if ((op == "CALL" || op == "TAILCALL") && r[a].kind == StringMethod) {
    if (!string_call(i, r, op == "TAILCALL")) return false;
    return op == "TAILCALL" ? finish(r, a, 1) : go(pc + 1, r);
  }
  if (op == "GETTABUP" || op == "GETFIELD" || op == "SELF") {
    for (size_t j = 0; j < strings.size(); j++) {
      const auto &access = strings[j];
      if (access.owner != inline_owner) continue;
      if (pc == access.fetch) {
        if (pc != access.load && (r[b].kind != StringTable || r[b].source != int(j))) return false;
        if (op == "SELF") {
          if (r[b].kind != StringData || a + 1 >= proto->stack) return false;
          r[a + 1] = r[b];
        }
        r[a] = {StringMethod, nullptr, false, int(j)};
        return go(pc + 1, r);
      }
      if (pc == access.load) {
        r[a] = {StringTable, nullptr, false, int(j)};
        return go(pc + 1, r);
      }
    }
    for (size_t j = 0; j < maths.size(); j++) {
      const auto &access = maths[j];
      if (pc == access.fetch) {
        if (pc != access.load && (r[b].kind != MathLibrary || r[b].source != int(j))) return false;
        r[a] = {MathFunction, nullptr, false, int(j)};
        return go(pc + 1, r);
      }
      if (pc == access.load) {
        r[a] = {MathLibrary, nullptr, false, int(j)};
        return go(pc + 1, r);
      }
    }
  }
  if ((op == "CALL" || op == "TAILCALL") && r[a].kind == MathFunction) {
    if (!math_call(i, r, op == "TAILCALL")) return false;
    return op == "TAILCALL" ? finish(r, a, 1) : go(pc + 1, r);
  }
  if (recursive() && (op == "CALL" || op == "TAILCALL")) {
    if (!recur(i, r, op == "TAILCALL")) return false;
    return op == "TAILCALL" ? finish(r, a, 1) : go(pc + 1, r);
  }
  if (op == "TAILCALL") {
    if (region() || self < 0 || i.k || b != proto->params + 1 || a + b > proto->stack || r[a].kind != Function ||
        r[a].source != ~self)
      return false;
    State tail(proto->stack);
    for (int j = 0; j < proto->params; j++) {
      if (r[a + 1 + j].kind != args[j].kind) return false;
      tail[j] = r[a + 1 + j];
    }
    useful = true;
    return go(entry, tail);
  }
  if (op == "CALL") {
    if (!inline_call(i, r)) return false;
    return go(pc + 1, r);
  }
  if (op == "RETURN1") return finish(r, a, 1);
  else if (op == "RETURN" && !i.k) return finish(r, a, b - 1);
  else if (op == "JMP") return go(pc + 1 + i.sj, r);
  else if (op == "EQ" || op == "EQI" || op == "EQK" || op == "LT" || op == "LE" || op == "LTI" || op == "GTI" ||
           op == "LEI" || op == "GEI" || op == "TEST" || op == "TESTSET") {
    useful = true;
    return test(pc, r);
  } else if (op == "FORPREP") return prepare(pc, r);
  else if (op == "FORLOOP") return latch(pc, r);
  else if (!assign(*proto, pc, r, inline_owner, records)) return false;
  return go(pc + 1, r);
}

NumericFlow::State NumericFlow::initial() const {
  State r(state_size());
  if (region()) {
    for (auto in : sources)
      if (in.source >= 0) r[in.source] = lookup(in.source);
    for (size_t j = 0; j < sources.size(); j++)
      if (sources[j].stored) r[field_slot(int(j))] = args[j];
    for (auto fn : callees)
      if (fn.source >= 0) r[fn.source] = lookup(fn.source);
    for (auto source : texts)
      if (source >= 0) r[source] = lookup(source);
  } else if (mapped) {
    for (int j = 0; j < proto->params; j++)
      r[j] = lookup(j);
  } else
    for (int j = 0; j < proto->params; j++)
      r[j] = args[j];
  return r;
}

bool NumericFlow::analyze(const BCProto &p, const Vec<Ty> &types, bool dynamic) {
  int span = region() ? exit - entry + 1 : p.count;
  proto = &p;
  if (span <= 0 || span > 512 || p.stack <= 0 || p.params > p.stack || span * state_size() > 16384) return false;
  if (!region() && !mapped &&
      (p.vararg || int(types.size()) < p.params ||
       (maths.empty() && int(types.size()) != p.params + p.upvalues - int(self >= 0))))
    return false;
  guarded = dynamic;
  for (auto t : types) {
    if (t != Ty::I64 && t != Ty::F64) return false;
    args.push_back(
      {t == Ty::I64 ? Integer : Number, nullptr, args.size() < 32 && (known_nonzero & (1u << args.size())) != 0});
  }
  if (recursive()) args[rank].progress = Initial;
  return propagate(initial(), span);
}

bool NumericFlow::propagate(const State &start, int span) {
  input.resize(proto->count + int(inline_owner != 256));
  queued.resize(proto->count, 0);
  if (!join(entry, start)) return false;
  int budget = 8 * span;
  while (!pending.empty()) {
    int pc = pending.back();
    pending.pop_back();
    queued[pc] = 0;
    if (--budget < 0 || !transfer(pc, input[pc])) return false;
  }
  if (!returns || (!useful && inline_owner == 256)) return false;
  for (auto &s : input)
    if (!s.empty()) {
      cost += 2;
      for (auto &v : s)
        if (v.type() != Ty::None) ++cost;
    }
  return cost < 4096;
}

void NumericFlow::emit(Emitter &code, const Vec<Node *> *external) {
  for (size_t j = 0; j < args.size(); j++)
    args[j].node = external ? (*external)[j] : code.args[j];
  emit_blocks(code, initial());
  if (miss) {
    code.here = miss;
    code.ret(code.integer(0));
  }
  if (external) code.here = blocks[exit];
  else IR::remove_trivial_phis(code.f);
}

void NumericFlow::emit_blocks(Emitter &code, const State &incoming) {
  out = &code;
  blocks.resize(input.size(), nullptr);
  auto *start = out->here;
  for (size_t pc = 0; pc < input.size(); pc++) {
    if (input[pc].empty()) continue;
    out->here = blocks[pc] = out->f.new_block();
    for (auto &v : input[pc])
      if (v.type() != Ty::None) v.node = out->b().make(Op::Phi, v.type());
  }
  out->here = start;
  go(entry, incoming);
  for (int pc = 0; pc < proto->count; pc++) {
    if (!blocks[pc]) continue;
    out->here = blocks[pc];
    if (!transfer(pc, input[pc])) Ftl::fatal("FLua numeric flow changed during lowering");
  }
  out = nullptr;
}

}
