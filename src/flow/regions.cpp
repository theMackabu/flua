#include "flow/regions.h"
#include "flow/guards.h"

namespace Flua::AOT {

static int predict_callee(const BCProgram &bc, int index, int pc, int source) {
  while (source < 0) {
    auto &child = bc.protos[index];
    if (child.parent < 0 || ~source >= child.upvalues) return -1;
    source = bc_capture(&child, ~source);
    index = child.parent;
    const auto &p = bc.protos[index];
    for (pc = 0; pc < p.count; pc++) {
      const auto &i = p.ops[pc];
      if (StringView(i.name) == "CLOSURE" && i.bx == child.child_slot) break;
    }
    if (pc == p.count) return -1;
  }
  auto &p = bc.protos[index];
  while (pc--) {
    const auto &i = p.ops[pc];
    if (i.a == source && StringView(i.name) == "CLOSURE") return bc_child(&bc, index, i.bx);
  }
  return -1;
}

bool LoopRegions::Site::text(int source) {
  if (source == 256) return false;
  if (!contains(texts, source)) texts.push_back(source);
  return texts.size() <= 4;
}

bool LoopRegions::Site::unicode_call(const BCProto &p, int base) const {
  if (first < 2 || StringView(p.ops[first - 1].name) != "CALL" || p.ops[first - 1].a != base) return false;
  for (int j = first - 2; j >= 0 && first - j <= 16; j--) {
    const auto &op = p.ops[j];
    if (op.a != base) continue;
    if (StringView(op.name) != "GETFIELD" && StringView(op.name) != "GETTABUP") return false;
    auto k = bc_constant(&p, op.c);
    return k.type == BC_STRING && StringView(k.bytes, k.length) == "codes";
  }
  return false;
}

void LoopRegions::Site::add(int source) {
  for (auto in : inputs)
    if (in.source == source) return;
  inputs.push_back({source, -1});
}

void LoopRegions::Site::field(int source, int key, int owner, int capture, bool store) {
  for (auto &old : inputs)
    if (old.source == source && old.key == key && old.owner == owner && old.capture == capture) {
      old.stored |= store;
      return;
    }
  inputs.push_back({source, key, owner, capture, store});
}

bool LoopRegions::Site::check_stores(const BCProto &p) {
  int object = 256;
  for (auto in : inputs)
    if (in.stored) {
      ++updated_fields;
      object = in.source;
    }
  if (!updated_fields) return true;
  if (records || !callees.empty() || !strings.empty() || !maths.empty() || contains(outputs, object)) return false;
  Vec<StringView> keys;
  for (auto in : inputs)
    if (in.key != -1) {
      if (in.key < 0 || in.source != object || in.owner != 256 || in.capture >= 0) return false;
      auto k = bc_constant(&p, in.key);
      if (k.type != BC_STRING) return false;
      StringView key(k.bytes, k.length);
      if (contains(keys, key)) return false;
      keys.push_back(key);
    }
  return true;
}

bool LoopRegions::Site::add_call(const BCProgram &bc, int index, int pc, const Vec<int> &aliases) {
  auto &call = bc.protos[index].ops[pc];
  int source = aliases[call.a];
  if (source == 256 || callees.size() >= 4) return false;
  int id = predict_callee(bc, index, first, source);
  if (id < 0) return false;
  const auto &target = bc.protos[id];
  if (target.upvalues > 4 || target.vararg || target.count > 48 || target.params + 1 != call.b) return false;
  bool found = false;
  for (auto old : callees)
    if (old.source == source) found = true;
  bool local = local_heap && record_body(target);
  if (!found) callees.push_back({source, id, &target, local});
  if (stack_needed < call.a + 2 + target.stack) stack_needed = call.a + 2 + target.stack;
  if (local) return true;
  for (int j = 0; j < target.count; j++) {
    const auto &op = target.ops[j];
    StringView name = op.name;
    if ((name == "JMP" && op.sj < 0) || name == "FORPREP" || name == "FORLOOP") return false;
    if (name == "SELF") {
      StringAccess str;
      if (op.b >= target.params || !StringAccess::find(target, j, str) || !text(aliases[call.a + 1 + op.b]))
        return false;
      if (!found) {
        if (strings.size() >= 8) return false;
        str.owner = source;
        strings.push_back(str);
      }
      continue;
    }
    if (name == "GETUPVAL" || name == "GETTABUP") {
      if (op.b >= target.upvalues) return false;
      field(source, name == "GETUPVAL" ? -1 : op.c, source, op.b);
      continue;
    }
    if (name != "GETFIELD" && name != "GETI" && name != "GETTABLE") continue;
    if (op.b >= target.params) return false;
    int obj = aliases[call.a + 1 + op.b];
    if (obj == 256) return false;
    field(obj, name == "GETTABLE" ? sequence_key : name == "GETI" ? -2 - op.c : op.c, source);
  }
  return true;
}

bool LoopRegions::Site::collect(const BCProgram &bc, int index) {
  const auto &p = bc.protos[index];
  int base = ordinary ? bc_locals(&p, first) : p.ops[first].a;
  invariant_end = std::min(64, base);
  int temps = base + (ordinary ? 0 : 3);
  if (temps > p.stack || exit >= p.count || exit <= first + 1 || !base) return false;
  if (iterator) {
    const auto &fetch = p.ops[exit - 2];
    const auto &latch = p.ops[exit - 1];
    if (StringView(fetch.name) != "TFORCALL" || fetch.a != base || !fetch.c || StringView(latch.name) != "TFORLOOP" ||
        latch.a != base || latch.bx != exit - first - 1)
      return false;
    temps += fetch.c;
    if (temps > p.stack) return false;
  } else if (!ordinary && (StringView(p.ops[exit - 1].name) != "FORLOOP" || p.ops[exit - 1].a != base)) return false;
  auto read = [&](int reg) {
    if (reg < base) add(reg);
  };
  auto write = [&](int reg) {
    if (reg >= base) return;
    add(reg);
    for (int old : outputs)
      if (old == reg) return;
    outputs.push_back(reg);
  };
  Vec<int> aliases(p.stack, 256);
  Vec<int> functions(p.stack, -1);
  for (int j = 0; j < base; j++)
    aliases[j] = j;
  for (int pc = ordinary ? first : first + 1; pc < (ordinary ? exit : iterator ? exit - 2 : exit - 1); pc++) {
    const auto &i = p.ops[pc];
    StringView op = i.name;
    int a = i.a, b = i.b, c = i.c;
    if (op == "JMP" || op.starts_with("MMBIN") || op == "CLOSE") continue;
    if (local_heap && op == "NEWTABLE") {
      if (a < temps || pc + 1 >= exit || StringView(p.ops[pc + 1].name) != "EXTRAARG") return false;
      aliases[a] = 256;
      records = true;
      ++pc;
    } else if (records && (op == "SETFIELD" || op == "SETLIST" || op == "SETI")) {
      if (a < temps) return false;
      if (op != "SETLIST" && !i.k) read(c);
    } else if (op == "SETFIELD" || op == "SETTABUP") {
      int source = op == "SETFIELD" ? aliases[a] : ~a;
      if (source == 256 || (op == "SETTABUP" && a >= p.upvalues)) return false;
      field(source, b, 256, -1, true);
      if (!i.k) read(c);
    } else if (op == "LEN") {
      if (aliases[b] != 256) {
        if (!text(aliases[b])) return false;
      } else if (!records) return false;
      write(a);
    } else if (op == "GETTABUP" || op == "SELF") {
      StringAccess str;
      if (StringAccess::find(p, pc, str)) {
        if (strings.size() >= 8 || str.fetch >= (ordinary ? exit : exit - 1) || a < temps || p.ops[str.fetch].a < temps)
          return false;
        if (op == "SELF") {
          if (!text(aliases[b])) return false;
          aliases[a + 1] = aliases[b];
        }
        pc = str.fetch;
        functions[p.ops[pc].a] = int(strings.size()) + 256;
        strings.push_back(std::move(str));
        continue;
      }
      MathAccess access;
      if (!MathAccess::find(p, pc, access)) {
        if (op != "GETTABUP" || b >= p.upvalues) return false;
        field(~b, c, 256);
        aliases[a] = 256;
        functions[a] = -1;
        write(a);
        continue;
      }
      if (maths.size() >= 8 || access.fetch >= (ordinary ? exit : exit - 1)) return false;
      if (a < temps || p.ops[access.fetch].a < temps) return false;
      pc = access.fetch;
      functions[p.ops[pc].a] = int(maths.size());
      maths.push_back(std::move(access));
    } else if (op == "MOVE") {
      aliases[a] = aliases[b];
      functions[a] = functions[b];
      read(b);
      write(a);
    } else if (op == "UNM" || op == "BNOT" || op == "NOT") {
      read(b);
      write(a);
    } else if (op == "GETUPVAL") {
      aliases[a] = ~b;
      functions[a] = -1;
      add(~b);
      write(a);
    } else if (op == "CALL") {
      if (a < temps || (functions[a] < 0 && !add_call(bc, index, pc, aliases))) return false;
      if (functions[a] >= 256 && (a + 1 >= p.stack || !text(aliases[a + 1]))) return false;
      for (int j = a; j < p.stack; j++) {
        aliases[j] = 256;
        functions[j] = -1;
      }
    } else if (op == "GETFIELD" || op == "GETI" || op == "GETTABLE") {
      if (aliases[b] == 256) {
        if (!records || op == "GETTABLE") return false;
      } else {
        if (op == "GETTABLE") read(c);
        field(aliases[b], op == "GETTABLE" ? sequence_key : op == "GETI" ? -2 - c : c, 256);
      }
      write(a);
    } else if (op == "LOADI" || op == "LOADF" || op == "LOADK" || op == "LOADFALSE" || op == "LOADTRUE" ||
               op == "LFALSESKIP")
      write(a);
    else if (op == "LOADNIL") {
      for (int j = a; j <= a + b; j++)
        write(j);
    } else if (op == "TEST" || op == "EQK" || op == "EQI" || op == "LTI" || op == "GTI" || op == "LEI" || op == "GEI")
      read(a);
    else if (op == "TESTSET") {
      read(b);
      write(a);
    } else if (op == "EQ" || op == "LT" || op == "LE") {
      read(a);
      read(b);
    } else if (op == "FORPREP" || op == "FORLOOP") {
      if (a < temps) return false;
    } else if (Arithmetic::decode(op) != Arithmetic::Invalid) {
      read(b);
      if (op.back() != 'K' && op.back() != 'I') read(c);
      write(a);
    } else return false;
  }
  Vec<Input> kept;
  for (auto in : inputs) {
    bool used = true;
    if (in.key == -1 && in.capture < 0) {
      for (auto target : callees)
        if (target.source == in.source) used = false;
      if (contains(texts, in.source)) used = false;
      for (auto other : inputs)
        if (other.source == in.source && other.key != -1) used = false;
    }
    if (used) kept.push_back(in);
  }
  inputs = std::move(kept);
  if (iterator) {
    unicode = unicode_call(p, base);
    if (unicode) {
      if (!text(base + 1)) return false;
    } else field(base + 1, sequence_key, 256);
  } else if (!ordinary)
    for (int j = 0; j < 3; j++)
      add(base + j);
  return inputs.size() <= 10 && check_stores(p) && (!outputs.empty() || updated_fields);
}

bool LoopRegions::Site::analyze(const BCProgram &bc, int index, int &remaining, const Feedback &feedback) {
  const auto &p = bc.protos[index];
  if (!collect(bc, index)) return false;
  unsigned all = (1u << inputs.size()) - 1;
  unsigned locals = (1u << (inputs.size() - (ordinary || iterator ? 0 : 3))) - 1;
  unsigned accumulators = 0, arrays = 0;
  for (unsigned j = 0; j < inputs.size(); j++) {
    for (int reg : outputs)
      if (reg == inputs[j].source) accumulators |= 1u << j;
    if (inputs[j].stored) accumulators |= 1u << j;
    if (inputs[j].key == sequence_key) arrays |= 1u << j;
  }
  auto order = feedback.preferred(index, first, inputs.size());
  for (auto mask : {0u, accumulators, locals, all, arrays | accumulators})
    if (!contains(order, mask)) order.push_back(mask);
  for (auto mask : order) {
    NumericFlow flow;
    if (iterator) flow.iterator = p.ops[first].a;
    flow.unicode = unicode;
    flow.entry = first;
    flow.exit = exit;
    flow.field_state = updated_fields != 0;
    flow.outputs = outputs;
    flow.callees = callees;
    flow.maths = maths;
    flow.strings = strings;
    flow.texts = texts;
    if (records && !flow.records.prepare(p, first, exit)) return false;
    Vec<Ty> types;
    for (unsigned j = 0; j < inputs.size(); j++) {
      types.push_back(mask & (1u << j) ? Ty::F64 : Ty::I64);
      flow.sources.push_back(inputs[j]);
    }
    if (!flow.analyze(p, types, true) || flow.cost > remaining) continue;
    remaining -= flow.cost;
    variants.push_back({mask, std::move(flow)});
  }
  return !variants.empty();
}

void LoopRegions::Site::emit(Emitter &out, BB *after) {
  BB *check = out.f.new_block(), *regular = out.f.new_block();
  u64 writes = 0;
  for (int reg : outputs)
    if (reg < invariant_end) writes |= u64{1} << reg;
  auto *ok =
    out.call(helper(out.m, "flua_rt_loop_ok"), {out.args[0], out.args[1], out.integer(stack_needed),
                                                out.integer(invariant_end), out.b().constant(Ty::I64, i64(writes))});
  Node *limit = nullptr;
  if (iterator) {
    limit = out.call(helper(out.m, unicode ? "flua_rt_utf8_limit" : "flua_rt_iterator_limit"),
                     {out.args[1], out.integer(variants[0].body.iterator)});
    auto *valid = out.b().cmp(Op::Sge, limit, out.b().constant(Ty::I64, 0));
    ok = out.b().make(Op::And, Ty::I32, {ok, valid});
  }
  Vec<Node *> lengths;
  for (int source : texts) {
    auto *n = out.call(helper(out.m, "flua_rt_string_length"), {out.args[1], out.integer(source)});
    lengths.push_back(n);
    auto *valid = out.b().cmp(Op::Sge, n, out.b().constant(Ty::I64, 0));
    ok = out.b().make(Op::And, Ty::I32, {ok, valid});
  }
  for (auto &str : strings)
    ok = out.b().make(Op::And, Ty::I32, {ok, str.check(out)});
  for (auto &math : maths)
    ok = out.b().make(Op::And, Ty::I32, {ok, math.check(out)});
  for (auto target : callees) {
    auto *same =
      out.call(helper(out.m, "flua_rt_callee"), {out.args[1], out.integer(target.source), out.integer(target.id)});
    ok = out.b().make(Op::And, Ty::I32, {ok, same});
  }
  out.b().branch(out.b().cmp(Op::Ne, ok, out.integer(0)), check, regular);
  out.here = check;
  InputGuard guard(out, inputs, first);
  for (auto &variant : variants) {
    BB *hit = out.f.new_block(), *next = out.f.new_block();
    out.b().branch(guard.match(out, variant.floating), hit, next);
    out.here = hit;
    String name = out.f.name + "_loop_" + std::to_string(first) + "_" + std::to_string(variant.floating);
    auto *body = function(out.m, name, {});
    Vec<Node *> args;
    for (size_t j = 0; j < inputs.size(); j++) {
      auto ty = inputs[j].key == sequence_key ? IR::ptr_ty : variant.body.args[j].type();
      body->params.push_back(ty);
      args.push_back(inputs[j].key == sequence_key ? guard.slots[j] : out.b().load(ty, ty, guard.slots[j]));
    }
    for (size_t j = 0; j < texts.size(); j++) {
      body->params.push_back(IR::ptr_ty);
      body->params.push_back(Ty::I64);
      args.push_back(out.call(helper(out.m, "flua_rt_string_data"), {out.args[1], out.integer(texts[j])}));
      args.push_back(lengths[j]);
    }
    if (iterator) {
      body->params.push_back(Ty::I64);
      args.push_back(limit);
    }
    body->params.push_back(Ty::I64);
    args.push_back(out.args[1]);
    Emitter code(out.m, body);
    variant.body.emit(code);
    code.done();
    auto *ran = out.call_range(body, args);
    out.b().branch(out.b().cmp(Op::Ne, ran, out.integer(0)), after, regular);
    out.here = next;
  }
  out.b().branch(nullptr, regular);
  out.here = regular;
}

void LoopRegions::analyze(const BCProgram &bc, int index, int &budget, const Feedback &feedback, bool local_heap) {
  const auto &p = bc.protos[index];
  if (p.count > 4096) return;
  for (int pc = 0; pc < p.count && budget > 0; pc++) {
    const auto &i = p.ops[pc];
    bool ordinary = i.loop_end > pc;
    bool iterator = !ordinary && StringView(i.name) == "TFORPREP";
    if (!ordinary && ((!iterator && StringView(i.name) != "FORPREP") || i.bx > 256)) continue;
    Site site{pc, ordinary ? i.loop_end : pc + 2 + i.bx + int(iterator), ordinary, iterator};
    if (site.exit - pc > 256) continue;
    site.local_heap = local_heap;
    if (!site.analyze(bc, index, budget, feedback)) continue;
    pc = site.exit - 1;
    sites.push_back(std::move(site));
  }
}

void LoopRegions::emit(int pc, Emitter &out, Vec<BB *> &blocks) {
  for (auto &site : sites)
    if (site.first == pc) {
      site.emit(out, blocks[site.exit]);
      if (site.ordinary) blocks[pc] = out.here;
    }
}

void LoopRegions::explain(const BCProto &p, int index) const {
  for (auto &site : sites)
    std::printf("Guarded native loop in lua_proto_%d on line %d (%zu variants, %zu guarded callee%s).\n", index,
                p.ops[site.first].line, site.variants.size(), site.callees.size(), site.callees.size() == 1 ? "" : "s");
}

}
