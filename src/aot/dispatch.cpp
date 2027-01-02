#include "aot/emitter.h"
#include "flow/regions.h"
#include "ir/cfg.h"
#include "ir/passes.h"

namespace Flua::AOT {

Vec<BB *> Emitter::entries(Node *selector, int count, const BCProto *synchronous) {
  Vec<BB *> blocks;
  bool dispatch = count > 1 && !synchronous;
  for (int j = 0; j < count; j++) {
    blocks.push_back(f.new_block());
    if (synchronous && j && StringView(synchronous->ops[j - 1].name) == "CALL") dispatch = true;
  }
  if (!dispatch) {
    b().branch(nullptr, blocks.front());
    return blocks;
  }
  BB *bad = f.new_block();
  auto *term = b().make(Op::Switch, Ty::None, {selector});
  term->imm = 0;
  auto link = [&](BB *to) {
    here->succs.push_back(to);
    to->preds.push_back(here);
  };
  link(bad);
  for (unsigned j = 0; j < unsigned(count); j++) {
    if (synchronous && j && StringView(synchronous->ops[j - 1].name) != "CALL") continue;
    link(blocks[j]);
    f.switch_cases.push_back({j, j, unsigned(f.switch_cases.size() + 1)});
  }
  f.switches.push_back({0, unsigned(f.switch_cases.size()), false, ~0u});
  here = bad;
  ret(call(helper(m, "flua_rt_badpc"), {args[0]}));
  return blocks;
}

Node *Emitter::operation(const BCIns &op, int pc, bool trace) {
  auto *fn = helper(m, "flua_op_" + String(op.name));
  if (StringView(op.name) == "TFORCALL" || StringView(op.name) == "TFORLOOP")
    return call(fn, {args[0], args[1], integer((int)op.word), integer(pc), integer(trace)});
  return call(fn, {args[0], args[1], integer((int)op.word), integer(pc)});
}

int Emitter::array_block(const BCProto &p, int pc, int end, const Vec<BB *> &blocks, Vec<Node *> &calls) {
  bool written[256] = {};
  int reads = 0, stop = pc;
  constexpr int max_operations = 24;
  for (int n = 0; n < max_operations && stop < end; ++n) {
    const auto &i = p.ops[stop];
    StringView op = i.name;
    if (op == "GETTABLE" && !written[i.b]) {
      ++reads;
      ++stop;
    } else if ((op == "ADD" || op == "SUB" || op == "MUL" || op == "ADDI") && stop + 1 < end &&
               StringView(p.ops[stop + 1].name).starts_with("MMBIN")) {
      stop += 2;
    } else break;
    written[i.a] = true;
  }
  if (reads < 2 || stop >= p.count) return stop;
  auto *fallback = f.new_block();
  auto *slot = f.new_inst(Op::Alloca, IR::ptr_ty);
  slot->imm = 8;
  slot->set_align(8);
  f.blocks[0]->insert_at(0, slot);
  auto checked = [&](Node *hit) {
    calls.push_back(hit);
    auto *next = f.new_block();
    b().branch(b().cmp(Op::Ne, hit, integer(0)), next, fallback);
    here = next;
    return b().load(Ty::I64, Ty::I64, slot);
  };
  Node *values[256] = {};
  auto read = [&](int reg) {
    if (!values[reg]) values[reg] = checked(call(helper(m, "flua_rt_read_integer"), {args[1], integer(reg), slot}));
    return values[reg];
  };
  for (int k = pc; k < stop;) {
    const auto &i = p.ops[k++];
    StringView op = i.name;
    if (op == "GETTABLE") {
      auto *index = read(i.c);
      values[i.a] = checked(call(helper(m, "flua_rt_read_element"), {args[1], integer(i.b), index, slot}));
    } else {
      auto *x = read(i.b);
      auto *y = op == "ADDI" ? b().constant(Ty::I64, i.c - 127) : read(i.c);
      Op kind = op == "MUL" ? Op::Mul : op == "SUB" ? Op::Sub : Op::Add;
      values[i.a] = b().make(kind, Ty::I64, {x, y});
      ++k;
    }
  }
  for (int reg = 0; reg < p.stack; ++reg)
    if (written[reg]) calls.push_back(call(helper(m, "flua_rt_put_i64"), {args[1], integer(reg), values[reg]}));
  b().branch(nullptr, blocks[stop]);
  here = fallback;
  return stop;
}

void Emitter::proto(const BCProto &p, LoopRegions &regions, bool synchronous, bool speed) {
  constexpr size_t inline_budget = 48;
  constexpr int small_function = 16;
  Vec<Node *> inline_calls;
  int loop_end = 0, scanned = 0;
  auto blocks = entries(args[2], p.count, synchronous ? &p : nullptr);
  auto target = [&](int pos) -> BB * {
    if (pos < 0 || pos >= p.count) Ftl::fatal("invalid Lua branch in {}", f.name);
    return blocks[pos];
  };
  for (int pc = 0; pc < p.count; pc++) {
    here = blocks[pc];
    const BCIns &op = p.ops[pc];
    String name = op.name;
    if (name == "EXTRAARG") {
      ret(call(helper(m, "flua_rt_badpc"), {args[0]}));
      continue;
    }
    if (name == "FORPREP" || name == "TFORPREP" || op.loop_end) regions.emit(pc, *this, blocks);
    if (op.loop_end > loop_end) loop_end = op.loop_end;
    if (name == "FORPREP" || name == "TFORPREP") loop_end = std::max(loop_end, pc + 1 + op.bx);
    if (speed && synchronous && pc < loop_end && pc >= scanned && inline_calls.size() < inline_budget)
      scanned = array_block(p, pc, std::min(loop_end, p.count), blocks, inline_calls);
    auto *next = operation(op, pc);
    if (speed && p.count <= small_function && (name == "LT" || name == "LE" || name == "EQ"))
      inline_calls.push_back(next);
    auto jump = [&](int pos) { b().branch(nullptr, target(pos)); };
    auto cond = [&](int first, int other) {
      if (first == other) {
        jump(first);
        return;
      }
      auto *test = b().cmp(Op::Eq, next, integer(first));
      b().branch(test, target(first), target(other));
    };
    if (name == "RETURN" || name == "RETURN0" || name == "RETURN1" || name == "TAILCALL") {
      ret(next);
    } else if (name == "CALL") {
      BB *transfer = f.new_block();
      b().branch(b().cmp(Op::Slt, next, integer(0)), transfer, target(pc + 1));
      here = transfer;
      ret(next);
    } else if (name == "JMP") jump(pc + 1 + op.sj);
    else if (name == "FORLOOP" || name == "TFORLOOP") cond(pc + 1, pc + 1 - op.bx);
    else if (name == "FORPREP") cond(pc + 1, pc + 2 + op.bx);
    else if (name == "TFORPREP" || name == "TFORCALL") {
      int at = name == "TFORPREP" ? pc + 1 + op.bx : pc;
      if (at + 1 >= p.count || StringView(p.ops[at].name) != "TFORCALL" || StringView(p.ops[at + 1].name) != "TFORLOOP")
        Ftl::fatal("invalid Lua iterator sequence");
      if (name == "TFORPREP") operation(p.ops[at], at, false);
      next = operation(p.ops[at + 1], at + 1, false);
      cond(at + 2, at + 2 - p.ops[at + 1].bx);
    } else if (name == "LOADKX" || name == "LFALSESKIP" || name == "NEWTABLE" || (name == "SETLIST" && op.k))
      jump(pc + 2);
    else if (name == "EQ" || name == "LT" || name == "LE" || name == "EQK" || name == "EQI" || name == "LTI" ||
             name == "LEI" || name == "GTI" || name == "GEI" || name == "TEST" || name == "TESTSET") {
      if (pc + 1 >= p.count || String(p.ops[pc + 1].name) != "JMP") Ftl::fatal("Lua test missing jump");
      cond(pc + 2, pc + 2 + p.ops[pc + 1].sj);
    } else if (pc + 1 < p.count && String(p.ops[pc + 1].name).starts_with("MMBIN")) {
      cond(pc + 1, pc + 2);
    } else jump(pc + 1);
  }
  if (!inline_calls.empty()) IR::inline_call_sites(f, inline_calls);
  if (synchronous) IR::remove_unreachable(f);
  done();
}

}
