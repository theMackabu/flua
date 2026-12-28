#include "flow/graph.h"

namespace Flua::AOT {

bool NumericFlow::element(Value object, Value key, Value &dest) {
  if (object.kind != Record || key.kind != Integer) return false;
  useful = true;
  for (size_t j = 0; j < sources.size(); j++) {
    if (sources[j].source != object.source || sources[j].key != sequence_key) continue;
    auto &seq = args[j];
    dest = {seq.kind};
    if (!out) return true;
    auto *slot = out->f.new_inst(Op::Alloca, IR::ptr_ty);
    slot->imm = 8;
    slot->set_align(8);
    out->f.blocks[0]->insert_at(0, slot);
    auto *match = out->call(helper(out->m, "flua_rt_element"),
                            {seq.node, key.node, out->integer(seq.kind == Integer ? 1 : 2), slot});
    auto *ok = out->f.new_block();
    if (!miss) miss = out->f.new_block();
    out->b().branch(out->b().cmp(Op::Ne, match, out->integer(0)), ok, miss);
    out->here = ok;
    dest.node = out->b().load(dest.type(), dest.type(), slot);
    return true;
  }
  return false;
}

bool NumericFlow::record_assign(const BCProto &p, int &pc, State &r, const RecordLayout &layout) {
  const auto &i = p.ops[pc];
  StringView op = i.name;
  if (op == "NEWTABLE") {
    int base = layout.base(pc, p.stack);
    if (base < 0 || pc + 1 >= p.count || StringView(p.ops[pc + 1].name) != "EXTRAARG") return false;
    ++pc;
    r[i.a] = {Temporary, nullptr, false, base};
    for (size_t j = 0; j < layout.keys.size(); j++)
      r[base + j] = {Nil};
    return true;
  }
  if (op == "GETFIELD" || op == "GETI" || op == "LEN") {
    auto obj = r[i.b];
    if (obj.kind != Temporary) return false;
    if (op == "LEN") {
      int count = 0, max = 0;
      for (size_t k = 0; k < layout.keys.size(); k++) {
        int key = layout.keys[k];
        if (key >= -2) continue;
        auto v = r[obj.source + k];
        if (v.kind == Unknown) return false;
        if (v.kind != Nil) {
          ++count;
          max = std::max(max, -2 - key);
        }
      }
      if (max != count) return false;
      r[i.a] = integer(count);
      return true;
    }
    int pos = layout.offset(obj.source, op == "GETFIELD" ? i.c : -2 - i.c);
    if (pos < 0 || r[pos].kind == Unknown) return false;
    r[i.a] = r[pos];
    return true;
  }
  auto obj = r[i.a];
  if (obj.kind != Temporary) return false;
  auto store = [&](int key, Value v) {
    int pos = layout.offset(obj.source, key);
    if (pos < 0 || (!v.numeric() && v.kind != Boolean && v.kind != Nil)) return false;
    r[pos] = v;
    return true;
  };
  if (op == "SETLIST") {
    if (!i.vb || i.k || i.a + i.vb >= p.stack) return false;
    for (int j = 1; j <= i.vb; j++)
      if (!store(-2 - i.vc - j, r[i.a + j])) return false;
    return true;
  }
  if (op != "SETFIELD" && op != "SETI") return false;
  return store(op == "SETFIELD" ? i.b : -2 - i.b, i.k ? constant(i.c, &p) : r[i.c]);
}

bool NumericFlow::assign(const BCProto &p, int &pc, State &r, int owner, const RecordLayout &layout) {
  const auto &i = p.ops[pc];
  int a = i.a, b = i.b, c = i.c;
  StringView op = i.name;
  if (owner == 256 && field_state && (op == "SETFIELD" || op == "SETTABUP")) {
    if (op == "SETFIELD" && r[a].kind != Record) return false;
    int source = op == "SETTABUP" ? ~a : r[a].source;
    for (size_t j = 0; j < sources.size(); j++) {
      auto in = sources[j];
      if (in.stored && in.source == source && in.key == b) {
        auto value = i.k ? constant(c, &p) : r[c];
        if (value.kind != args[j].kind) return false;
        r[field_slot(int(j))] = value;
        useful = true;
        return true;
      }
    }
    return false;
  }
  if (owner != 256 && (op == "GETUPVAL" || op == "GETTABUP")) {
    int key = op == "GETTABUP" ? c : -1;
    for (size_t j = 0; j < sources.size(); j++) {
      const auto &in = sources[j];
      if (in.source == owner && in.owner == owner && in.capture == b && in.key == key) {
        r[a] = args[j];
        return true;
      }
    }
    return false;
  }
  if (op == "NEWTABLE" || op == "SETLIST" || op == "SETFIELD" || op == "SETI" || op == "LEN" ||
      ((op == "GETFIELD" || op == "GETI") && r[b].kind == Temporary))
    return record_assign(p, pc, r, layout);
  if (op == "GETTABLE") return element(r[b], r[c], r[a]);
  if (op == "GETFIELD" || op == "GETI" || op == "GETTABUP") {
    if (op != "GETTABUP" && r[b].kind != Record) return false;
    int source = op == "GETTABUP" ? ~b : r[b].source;
    int key = op == "GETI" ? -2 - c : c;
    for (size_t j = 0; j < sources.size(); j++) {
      auto in = sources[j];
      if (in.source == source && in.owner == owner && in.key == key && in.capture < 0) {
        r[a] = in.stored ? r[field_slot(int(j))] : args[j];
        return true;
      }
    }
    return false;
  }
  if (op == "MOVE") r[a] = r[b];
  else if (op == "LOADI") r[a] = integer(i.sbx);
  else if (op == "LOADF") r[a] = real(double(i.sbx));
  else if (op == "LOADK") {
    r[a] = constant(i.bx, &p);
    if (r[a].kind == Unknown) return false;
  } else if (op == "GETUPVAL") {
    if (owner != 256 || b >= p.upvalues) return false;
    if (region() || mapped || !maths.empty()) r[a] = lookup(~b);
    else if (b == self) r[a] = {Function, nullptr, false, ~b};
    else r[a] = args[proto->params + b - int(self >= 0 && b > self)];
  } else if (op == "LOADNIL") {
    for (int j = a; j <= a + b; j++)
      r[j] = {Nil};
  } else if (op == "LOADFALSE" || op == "LOADTRUE") {
    r[a] = boolean(op == "LOADTRUE");
  } else if (op == "NOT") {
    if (r[b].kind == Unknown) return false;
    if (r[b].kind == Boolean) r[a] = {Boolean, out ? out->b().cmp(Op::Eq, r[b].node, out->integer(0)) : nullptr};
    else r[a] = boolean(r[b].kind == Nil);
  } else if (op == "UNM" || op == "BNOT") {
    if (!calculate(Arithmetic::decode(op), r[b], r[b], r[a])) return false;
  } else if (auto k = Arithmetic::decode(op); k != Arithmetic::Invalid) {
    if (pc + 1 >= p.count || !StringView(p.ops[pc + 1].name).starts_with("MMBIN")) return false;
    Value x = r[b], y = op.back() == 'I' ? integer(c - 127) : op.back() == 'K' ? constant(c, &p) : r[c];
    if (op == "SHLI") std::swap(x, y);
    if (!calculate(k, x, y, r[a])) return false;
    if (op == "ADDI" && c < 127 && x.progress == Initial) r[a].progress = Decreased;
    ++pc;
  } else return false;

  return true;
}

bool NumericFlow::inline_call(const BCIns &i, State &r) {
  int a = i.a;
  if (r[a].kind != Function || !i.b || !i.c || i.c > 5 || a + i.b > proto->stack || a + i.c - 1 > proto->stack)
    return false;
  for (auto target : callees) {
    if (target.source != r[a].source) continue;
    const auto &p = *target.body;
    if (p.params + 1 != i.b) return false;
    NumericFlow child;
    child.proto = &p;
    child.inline_owner = target.source;
    child.wanted = i.c - 1;
    child.guarded = true;
    child.args = args;
    child.sources = sources;
    child.strings = strings;
    if (target.records && !child.records.prepare(p, 0, p.count)) return false;
    State local(child.state_size());
    for (int j = 0; j < p.params; j++) {
      auto v = r[a + 1 + j];
      if (v.kind >= Function && v.kind != Record && v.kind != StringData) return false;
      local[j] = v;
    }
    if (!child.propagate(local, p.count)) return false;
    for (auto v : child.input.back())
      if (v.kind == Unknown) return false;
    if (!out && (cost += child.cost) >= 4096) return false;
    if (out) {
      child.miss = miss;
      child.emit_blocks(*out, local);
      miss = child.miss;
      out->here = child.blocks.back();
    }
    useful |= child.useful;
    compares_mixed |= child.compares_mixed;
    for (int j = a; j < proto->stack; ++j)
      r[j] = {};
    for (int j = 0; j < child.wanted; ++j)
      r[a + j] = child.input.back()[j];
    return true;
  }
  return false;
}

NumericFlow::Value NumericFlow::string_length(Value text) {
  return {Integer, out ? out->args[args.size() + 2 * text.source + 1] : nullptr};
}

bool NumericFlow::string_call(const BCIns &i, State &r, bool tail) {
  int a = i.a;
  auto &method = strings[r[a].source];
  if ((!tail && i.c != 2) || i.k || (i.b != 2 && (method.length || i.b != 3)) || a + i.b > proto->stack ||
      r[a + 1].kind != StringData)
    return false;
  auto text = r[a + 1];
  Value value = string_length(text);
  if (!method.length) {
    auto index = i.b == 2 ? integer(1) : r[a + 2];
    if (index.kind != Integer) return false;
    if (out) {
      auto ir = out->b();
      auto *relative = ir.make(Op::Add, Ty::I64, {value.node, index.node});
      auto *negative = ir.cmp(Op::Slt, index.node, ir.constant(Ty::I64, 0));
      auto *offset = ir.select(negative, relative, ir.offset(index.node, -1));
      auto *ok = out->f.new_block();
      if (!miss) miss = out->f.new_block();
      ir.branch(ir.cmp(Op::Ult, offset, value.node), ok, miss);
      out->here = ok;
      auto *data = out->args[args.size() + 2 * text.source];
      auto *address = out->b().make(Op::Add, IR::ptr_ty, {data, offset});
      auto *byte = out->b().load(Ty::I32, Ty::I8, address);
      value.node = out->b().make(Op::ZExt, Ty::I64, {byte});
    }
  }
  for (int j = a; j < proto->stack; j++)
    r[j] = {};
  r[a] = value;
  useful = true;
  return true;
}

bool NumericFlow::math_call(const BCIns &i, State &r, bool tail) {
  int a = i.a, n = i.b - 1;
  if (n < 1 || (!tail && i.c != 2) || a + n >= proto->stack || i.k) return false;
  auto k = maths[r[a].source].kind;
  Value x = r[a + 1], y = n >= 2 ? r[a + 2] : x, v;
  if (k == Arithmetic::Min || k == Arithmetic::Max) {
    v = x;
    if (!v.numeric()) return false;
    for (int j = 2; j <= n; j++)
      if (!calculate(k, v, r[a + j], v)) return false;
  } else {
    if (k == Arithmetic::Rem && n != 2) return false;
    if (k == Arithmetic::Atan && n == 1) y = integer(1);
    if (k == Arithmetic::Log && n == 2) k = Arithmetic::LogBase;
    if (n > 2 || !calculate(k, x, y, v)) return false;
  }
  for (int j = a; j < proto->stack; j++)
    r[j] = {};
  r[a] = v;
  return true;
}

}
