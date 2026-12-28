#include "flow/graph.h"

namespace Flua::AOT {

bool NumericFlow::join(int pc, const State &incoming, bool returning) {
  if (returning) {
    if (inline_owner == 256 || pc != proto->count) return false;
  } else if (pc < entry || pc >= proto->count || (region() && pc > exit)) return false;
  State &old = input[pc];
  if (out) {
    for (size_t j = 0; j < old.size(); j++)
      if (old[j].node) old[j].node->ops.push_back(incoming[j].node);
    return true;
  }
  bool changed = old.empty();
  if (changed) old = incoming;
  else
    for (size_t j = 0; j < old.size(); j++) {
      if (old[j].kind == Unknown) continue;
      if (old[j].kind != incoming[j].kind || old[j].source != incoming[j].source) {
        old[j] = {};
        changed = true;
      } else {
        if (old[j].nonzero && !incoming[j].nonzero) {
          old[j].nonzero = false;
          changed = true;
        }
        if (old[j].progress != Unrelated && old[j].progress != incoming[j].progress) {
          old[j].progress = Unrelated;
          changed = true;
        }
      }
    }
  if (changed && !returning && !queued[pc]) {
    queued[pc] = 1;
    pending.push_back(pc);
  }
  return true;
}

bool NumericFlow::go(int pc, const State &s) {
  if (!join(pc, s)) return false;
  if (out) out->b().branch(nullptr, blocks[pc]);
  return true;
}

bool NumericFlow::split(Node *cond, int yes, const State &on_true, int no, const State &on_false) {
  if (yes == no) return false;
  if (!join(yes, on_true) || !join(no, on_false)) return false;
  if (out) out->b().branch(cond, blocks[yes], blocks[no]);
  return true;
}

bool NumericFlow::test(int pc, State &r) {
  if (pc + 1 >= proto->count || StringView(proto->ops[pc + 1].name) != "JMP") return false;
  const auto &i = proto->ops[pc];
  StringView name = i.name;
  int jump = pc + 2 + proto->ops[pc + 1].sj;
  int yes = i.k ? jump : pc + 2, no = i.k ? pc + 2 : jump;
  State other = r;
  Node *cond = nullptr;
  if (name == "TEST" || name == "TESTSET") {
    Value v = name == "TEST" ? r[i.a] : r[i.b];
    if (v.kind == Unknown) return false;
    if (name == "TESTSET") (i.k ? r : other)[i.a] = v;
    if (v.kind != Boolean) return v.kind == Nil ? go(no, other) : go(yes, r);
    cond = v.node;
  } else {
    Value x = r[i.a], y;
    if (name == "EQK") y = constant(i.b);
    else if (name.back() == 'I') y = x.kind == Number ? real(i.b - 127) : integer(i.b - 127);
    else y = r[i.b];
    if (!compare(name, x, y, cond)) return false;
    if (name.back() == 'I' && i.b == 127 && x.kind == Integer) {
      if (name == "GTI" || name == "LTI") r[i.a].nonzero = true;
      else other[i.a].nonzero = true;
    }
  }
  return split(cond, yes, r, no, other);
}

bool NumericFlow::prepare(int pc, State &r) {
  const auto &i = proto->ops[pc];
  int a = i.a;
  if (a + 2 >= proto->stack) return false;
  Value start = r[a], limit = r[a + 1], step = r[a + 2];
  if (!start.numeric() || !limit.numeric() || !step.numeric() || !check_nonzero(step)) return false;
  useful = true;
  State skipped = r;
  Node *skip = nullptr;
  if (start.kind == Integer && step.kind == Integer) {
    Node *count = nullptr;
    if (out) {
      auto ir = out->b();
      auto *up = ir.cmp(Op::Sgt, step.node, integer(0).node);
      Node *valid = nullptr;
      if (limit.kind != Integer) limit.node = Arithmetic::forlimit(*out, limit.node, up, valid);
      auto *high = ir.select(up, limit.node, start.node);
      auto *low = ir.select(up, start.node, limit.node);
      skip = ir.cmp(Op::Slt, high, low);
      if (valid) skip = ir.make(Op::Or, Ty::I32, {skip, ir.cmp(Op::Eq, valid, out->integer(0))});
      auto *magnitude = ir.select(up, step.node, ir.make(Op::Neg, Ty::I64, {step.node}));
      count = ir.make(Op::UDiv, Ty::I64, {ir.make(Op::Sub, Ty::I64, {high, low}), magnitude});
    }
    r[a] = {Integer, count};
  } else {
    start = floating(start);
    step = floating(step);
    limit = floating(limit);
    if (out) {
      auto ir = out->b();
      auto *up = ir.cmp(Op::FGt, step.node, real(0).node);
      auto *past_upper = ir.cmp(Op::FLt, limit.node, start.node);
      auto *past_lower = ir.cmp(Op::FLt, start.node, limit.node);
      skip = ir.select(up, past_upper, past_lower);
    }
    r[a] = limit;
  }
  r[a + 1] = step;
  r[a + 2] = start;
  return split(skip, pc + 2 + i.bx, skipped, pc + 1, r);
}

bool NumericFlow::latch(int pc, State &r) {
  const auto &i = proto->ops[pc];
  int a = i.a;
  if (a + 2 >= proto->stack) return false;
  auto count = r[a], step = r[a + 1], index = r[a + 2];
  if (!index.numeric() || index.kind != count.kind || index.kind != step.kind) return false;
  State done = r;
  Node *more = nullptr;
  if (!calculate(Arithmetic::Add, index, step, r[a + 2])) return false;
  if (count.kind == Integer) {
    if (out) more = out->b().cmp(Op::Ne, count.node, integer(0).node);
    if (!calculate(Arithmetic::Sub, count, integer(1), r[a])) return false;
  } else if (out) {
    auto ir = out->b();
    auto *up = ir.cmp(Op::FGt, step.node, real(0).node);
    auto *below_upper = ir.cmp(Op::FLe, r[a + 2].node, count.node);
    auto *above_lower = ir.cmp(Op::FLe, count.node, r[a + 2].node);
    more = ir.select(up, below_upper, above_lower);
  }
  return split(more, pc + 1 - i.bx, r, pc + 1, done);
}

bool NumericFlow::finish(const State &r, int a, int n) {
  if (region() || n < 1 || n > 4 || a + n > proto->stack) return false;
  for (int j = 0; j < n; j++)
    if (r[a + j].kind == Unknown || r[a + j].kind >= Function) return false;
  if (inline_owner != 256) {
    State reply(std::max(1, wanted), Value{Nil});
    for (int j = 0; j < std::min(n, wanted); j++)
      reply[j] = r[a + j];
    returns = true;
    if (!join(proto->count, reply, true)) return false;
    if (out) out->b().branch(nullptr, blocks.back());
    return true;
  }
  if (!guarded) {
    if (n != 1 || !r[a].numeric() || ((returns || recursive()) && result != r[a].type())) return false;
    result = r[a].type();
  }
  returns = true;
  if (!out) return true;
  if (!guarded) {
    out->ret(r[a].node);
    return true;
  }
  for (int j = 0; j < n; j++) {
    auto v = r[a + j];
    Node *frame = out->args.back();
    if (v.kind == Nil) out->call(helper(out->m, "flua_rt_put_nil"), {frame, out->integer(j)});
    else {
      auto name = v.kind == Integer ? "flua_rt_put_i64" : v.kind == Number ? "flua_rt_put_f64" : "flua_rt_put_bool";
      out->call(helper(out->m, name), {frame, out->integer(j), v.node});
    }
  }
  out->ret(out->integer(n));
  return true;
}

bool NumericFlow::commit(const State &r) {
  returns = true;
  for (size_t j = 0; j < sources.size(); j++)
    if (sources[j].stored) {
      auto v = r[field_slot(int(j))];
      if (!v.numeric() || v.kind != args[j].kind) return false;
      if (out) {
        auto name = v.kind == Integer ? "flua_rt_set_field_i64" : "flua_rt_set_field_f64";
        out->call(helper(out->m, name),
                  {out->args.back(), out->integer(sources[j].source), out->integer(sources[j].key), v.node});
      }
    }
  for (int reg : outputs) {
    Value v = r[reg];
    if (!v.numeric()) return false;
    if (out && guarded)
      out->call(helper(out->m, v.kind == Integer ? "flua_rt_put_i64" : "flua_rt_put_f64"),
                {out->args.back(), out->integer(reg), v.node});
  }
  if (out && guarded) {
    if (auto *hit = IR::find_function(out->m, "flua_rt_loop_hit")) out->call(hit, {out->args.back()});
    out->ret(out->integer(1));
  }
  return true;
}

bool NumericFlow::iterate(int pc, State &r) {
  int key = iterator + 3;
  int cursor = unicode ? key - 1 : key;
  if (pc == entry) {
    useful = true;
    r[cursor] = integer(0);
    return go(exit - 2, r);
  }
  if (r[cursor].kind != Integer) return false;
  if (pc == exit - 2) {
    Node *more = nullptr;
    if (out) {
      auto *limit = out->args[out->args.size() - 2];
      more = out->b().cmp(Op::Ult, r[cursor].node, limit);
    }
    return split(more, exit - 1, r, exit, r);
  }
  if (pc != exit - 1) return false;
  Value index, value;
  if (!calculate(Arithmetic::Add, r[cursor], integer(1), index)) return false;
  auto state = lookup(iterator + 1);
  if (unicode) {
    if (state.kind != StringData) return false;
    value.kind = Integer;
    if (out) {
      auto ir = out->b();
      auto *data = out->args[args.size() + 2 * state.source];
      auto *limit = out->args[out->args.size() - 2];
      auto *pair = out->call(helper(out->m, "flua_utf8_next"), {data, limit, r[cursor].node});
      if (!miss) miss = out->f.new_block();
      auto *ok = out->f.new_block();
      ir.branch(ir.cmp(Op::Ne, pair, ir.constant(Ty::I64, 0)), ok, miss);
      out->here = ok;
      auto body = out->b();
      auto *width = body.make(Op::Shr, Ty::I64, {pair, body.constant(Ty::I64, 32)});
      r[cursor].node = body.make(Op::Add, Ty::I64, {r[cursor].node, width});
      value.node = body.make(Op::And, Ty::I64, {pair, body.constant(Ty::I64, 0xffffffffLL)});
    }
  } else if (!element(state, index, value)) return false;
  r[key] = index;
  int count = proto->ops[exit - 2].c;
  if (count >= 2) r[key + 1] = value;
  for (int j = 2; j < count; j++)
    r[key + j] = {Nil};
  return go(entry + 1, r);
}

}
