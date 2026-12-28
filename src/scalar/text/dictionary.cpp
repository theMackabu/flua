#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::independent_reductions(const BCProto &p, int first, int stop, int base, const Vec<Value> &regs, int count) {
  enum Role { Other, Number, Key, Accumulator };
  Vec<Role> role(256, Other);
  for (int j = 0; j < base; j++)
    if (regs[j].tag == Int) role[j] = Number;
  role[base + 3] = Key;
  if (count > 1) role[base + 4] = Number;
  for (int pc = first; pc < stop; pc++) {
    const auto &i = p.ops[pc];
    if (StringView(i.name).starts_with("MMBIN")) continue;
    if (i.a < base) {
      if (role[i.a] != Number) return false;
      role[i.a] = Accumulator;
    } else if (i.a < base + 3) return false;
  }
  for (int pc = first; pc < stop; pc++) {
    const auto &i = p.ops[pc];
    StringView op = i.name;
    int a = i.a;
    if (op.starts_with("MMBIN")) continue;
    if (a >= base) {
      if (op == "MOVE" && (role[i.b] == Number || role[i.b] == Key)) {
        role[a] = role[i.b];
        continue;
      }
      if (op == "LOADI" || (op == "LOADK" && bc_constant(&p, i.bx).type == BC_INT) ||
          (op == "LEN" && role[i.b] == Key) || ((op == "UNM" || op == "BNOT") && role[i.b] == Number)) {
        role[a] = Number;
        continue;
      }
    }
    auto kind = Arithmetic::decode(op);
    if (kind == Arithmetic::Invalid || kind == Arithmetic::Neg || kind == Arithmetic::BitNot ||
        kind == Arithmetic::RealDiv || kind == Arithmetic::Power)
      return false;
    bool rhs_reg = op.back() != 'K' && op.back() != 'I';
    if (op.back() == 'K' && bc_constant(&p, i.c).type != BC_INT) return false;
    bool left = role[i.b] == Number, right = !rhs_reg || role[i.c] == Number;
    if (a >= base) {
      if (!left || !right) return false;
      role[a] = Number;
      continue;
    }
    if (kind != Arithmetic::Add && kind != Arithmetic::Sub && kind != Arithmetic::Mul && kind != Arithmetic::BitAnd &&
        kind != Arithmetic::BitOr && kind != Arithmetic::BitXor)
      return false;
    if (i.b == a && right) continue;
    if (kind != Arithmetic::Sub && rhs_reg && i.c == a && left) continue;
    return false;
  }
  return true;
}

bool Plan::start_dictionary(const BCProto &p, int pc, Vec<Value> &regs, int &active) {
  int base = p.ops[pc].a, end = pc + 2 + p.ops[pc].bx;
  if (end >= p.count || StringView(p.ops[end - 1].name) != "TFORCALL" || StringView(p.ops[end].name) != "TFORLOOP" ||
      p.ops[end].bx != p.ops[pc].bx + 2 || p.ops[end].a != base || p.ops[end - 1].a != base ||
      regs[base + 2].tag != Nil || regs[base + 3].tag != Nil)
    return false;
  int count = p.ops[end - 1].c;
  if (count < 1 || count > 2 || base + 3 + count > 256 ||
      !independent_reductions(p, pc + 1, end - 1, base, regs, count))
    return decline("This traversal can observe the order of dictionary entries.");
  int slot = dictionaries.at(regs[base + 1].id);
  regs[base] = integer(0);
  regs[base + 1] = regs[base];
  regs[base + 2] = integer(1);
  open_loop(p, pc, regs, active, end, true, true);
  loops[active].dictionary = slot;
  auto pos = regs[base + 2];
  regs[base + 3] = emit(DictionaryLength, pos, {}, DictionaryKey);
  steps.back().dictionary = slot;
  if (count > 1) {
    regs[base + 4] = emit(DictionaryItem, pos, {}, Int);
    steps.back().dictionary = slot;
  }
  ++dictionary_reductions;
  return true;
}

bool Plan::dictionary_access(Value object, Value key, Value &item, bool store, const BCProto &p, int &pc, int active) {
  if (!store && key.tag == Nil) {
    item = literal({BC_NIL});
    return true;
  }
  if (object.tag != Table || growing_id(object.id) >= 0 || !key.text() || (store && item.tag != Int)) return false;
  int table = object.id;
  if (!dictionaries.count(table)) {
    if (dictionaries.size() >= 32 || !bundle || isolated_loop >= 0 ||
        (active >= 0 && table >= loops[outer_loop(active)].local_base) || ordinary_tables.count(table) ||
        meta.count(table) || buffer_id(table) >= 0 || row_views.count(table) || value_records.count(table) ||
        ended_tables.count(table) || !tables[table].empty())
      return false;
    for (const auto &entry : meta)
      if (entry.second == table) return false;
    int slot = int(dictionaries.size());
    dictionaries[table] = slot;
  }
  int mode = 0;
  if (key.tag == Owned && steps[key.id].action == OperateText) {
    const auto &op = text_ops[steps[key.id].x.id];
    if (op.kind == Upper || op.kind == Lower) {
      mode = op.kind == Upper ? 1 : 2;
      key = op.a;
    }
  }
  if (store) {
    if (external_object(table)) return false;
    emit(DictionaryWrite, key, item, Unknown);
  } else {
    Value fallback;
    if (pc + 3 < p.count && StringView(p.ops[pc + 1].name) == "TEST" && p.ops[pc + 1].a == p.ops[pc].a)
      fallback = integer_default(p, pc + 1);
    if (fallback.tag == Int) {
      item = emit(DictionaryRead, key, fallback, Int);
      pc += 3;
    } else item = emit(DictionaryLookup, key, {}, OptionalInt);
  }
  steps.back().key_case = mode;
  steps.back().dictionary = dictionaries.at(table);
  return true;
}

Value Plan::integer_default(const BCProto &p, int pc) {
  if (pc + 2 >= p.count || !p.ops[pc].k || StringView(p.ops[pc + 1].name) != "JMP" || p.ops[pc + 1].sj != 1) return {};
  const auto &fallback = p.ops[pc + 2];
  if (fallback.a != p.ops[pc].a) return {};
  if (StringView(fallback.name) == "LOADI") return integer(fallback.sbx);
  if (StringView(fallback.name) == "LOADK") {
    auto k = bc_constant(&p, fallback.bx);
    if (k.type == BC_INT) return literal(k);
  }
  return {};
}

}
