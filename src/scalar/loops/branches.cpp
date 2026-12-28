#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

int Diamond::Fork::boundary() const {
  return alternate ? join : split - int(split != join);
}

bool Diamond::open() const {
  return !stack.empty();
}

void Diamond::Fork::remember(int table, const String &key, Value before) {
  for (const auto &field : fields)
    if (field.table == table && field.key == key) return;
  fields.push_back({table, key, before, before});
}

int Diamond::local_exit(const BCProto &p, int dest) const {
  if (open()) {
    int end = stack.back().boundary();
    if (StringView(p.ops[end].name) == "JMP" && end + 1 + p.ops[end].sj == dest) return end;
  }
  return dest;
}

bool Diamond::begin(Plan &plan, const BCProto &p, int &pc, const Vec<Value> &r, Op test, Value x, Value y) {
  if (stack.size() >= 32) return false;
  int split = local_exit(p, pc + 2 + p.ops[pc + 1].sj);
  if (split <= pc + 2 || split >= p.count) return false;
  int join = split;
  if (StringView(p.ops[split - 1].name) == "JMP") {
    join = local_exit(p, join + p.ops[split - 1].sj);
    if (join <= split || join >= p.count) return false;
  }
  if (open() && join > stack.back().boundary()) return false;
  stack.push_back({split, join, false, r});
  plan.branch_depth = std::max(plan.branch_depth, int(stack.size()));
  plan.steps.push_back({Branch, x, y, {}, test, bool(p.ops[pc].k)});
  ++pc;
  return true;
}

bool Diamond::present(Plan &plan, const BCProto &p, int &pc, Vec<Value> &r, Value tested) {
  Vec<Fork::Refined> facts;
  int group = plan.match_group.count(tested.id) ? plan.match_group.at(tested.id) : -1;
  Value nil = plan.literal({BC_NIL});
  for (int j = 0; j < p.stack; ++j) {
    Value value = r[j];
    if (!value.optional_text() && value.tag != OptionalInt) continue;
    if (value.id != tested.id &&
        (group < 0 || !plan.match_group.count(value.id) || plan.match_group.at(value.id) != group))
      continue;
    Value present =
      value.tag == OptionalSpan ? Value{Span, value.id} : plan.emit(DictionaryDefault, value, plan.integer(0), Int);
    facts.push_back(p.ops[pc].k ? Fork::Refined{j, nil, present} : Fork::Refined{j, present, nil});
  }
  if (!begin(plan, p, pc, r, Op::Ne, tested, {})) return false;
  stack.back().facts = std::move(facts);
  for (auto &fact : stack.back().facts)
    r[fact.slot] = fact.yes;
  return true;
}

bool Diamond::store(Plan &plan, int active, Value table, Value key, Value value) {
  if (table.tag == Table && plan.row_views.count(table.id)) return plan.raw_field(table, key, value, true);
  if (open()) {
    if (table.tag != Table || key.tag != Bytes || !value.number()) return false;
    const auto *k = plan.known(key);
    String name = "." + String(k->bytes, k->length);
    auto &fields = plan.tables[table.id];
    auto it = fields.find(name);
    if (it == fields.end() || it->second.tag != value.tag) return false;
    for (auto &f : stack)
      f.remember(table.id, name, it->second);
  }
  return plan.loop_store(active, table, key, value);
}

bool Diamond::advance(Plan &plan, int &pc, Vec<Value> &r, int top) {
  while (open()) {
    auto &f = stack.back();
    if (pc < f.boundary()) break;
    if (pc != f.boundary() || top >= 0) return false;
    if (!f.alternate) {
      f.first = r;
      std::copy(f.before.begin(), f.before.end(), r.begin());
      for (auto &fact : f.facts)
        r[fact.slot] = fact.no;
      for (auto &field : f.fields) {
        auto &value = plan.tables[field.table].at(field.key);
        field.first = value;
        value = field.before;
      }
      plan.steps.push_back({Alternate});
      f.alternate = true;
      pc = f.split;
      continue;
    }
    plan.steps.push_back({Join});
    for (auto &fact : f.facts) {
      int k = fact.slot;
      if (f.first[k].tag == fact.yes.tag && f.first[k].id == fact.yes.id && r[k].tag == fact.no.tag &&
          r[k].id == fact.no.id)
        f.first[k] = r[k] = f.before[k];
    }
    for (int k = 0; k < 256; k++) {
      Value a = f.first[k], b = r[k];
      if (a.tag == b.tag && a.id == b.id) continue;
      if (a.tag == b.tag &&
          (a.number() || a.tag == Argument || a.tag == OptionalInt || a.tag == TextPtr || a.tag == Predicate))
        r[k] = plan.emit(Merge, a, b, a.tag);
      else r[k] = {};
    }
    for (const auto &field : f.fields) {
      auto &value = plan.tables[field.table].at(field.key);
      if (value.tag != field.first.tag) return false;
      if (value.id != field.first.id) {
        value = plan.emit(Merge, field.first, value, value.tag);
        ++plan.field_merges;
      }
    }
    stack.pop_back();
  }
  return true;
}

void DiamondIR::begin(Emitter &out, const Step &s, const Vec<Node *> &values) {
  auto ir = out.b();
  Node *y = s.y.tag == Unknown ? ir.constant(values[s.x.id]->ty, 0) : values[s.y.id];
  Node *cond = ir.cmp(s.test, values[s.x.id], y);
  BB *first = out.f.new_block();
  other = out.f.new_block();
  join = out.f.new_block();
  ir.branch(cond, s.jump_true ? other : first, s.jump_true ? first : other);
  out.here = first;
}

}
