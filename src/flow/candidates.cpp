#include "flow/specialize.h"

namespace Flua::AOT {

bool Specializations::Candidate::unreferenced(const BCProto &p, int slot) {
  for (int pc = 0; pc < p.count; pc++) {
    const auto &i = p.ops[pc];
    StringView op = i.name;
    if (op.starts_with("MMBIN") || op == "JMP" || op == "RETURN0") continue;
    if (op == "TEST" || op == "EQI" || op == "EQK" || op == "LTI" || op == "LEI" || op == "GTI" || op == "GEI" ||
        op == "RETURN1") {
      if (i.a == slot) return false;
      continue;
    }
    if (op == "EQ" || op == "LT" || op == "LE") {
      if (i.a == slot || i.b == slot) return false;
      continue;
    }
    if (i.a <= slot) return false;
    auto kind = Arithmetic::decode(op);
    if (kind != Arithmetic::Invalid) {
      if (i.b == slot) return false;
      if (op.back() != 'I' && op.back() != 'K' && op != "UNM" && op != "BNOT" && i.c == slot) return false;
    } else if (op == "MOVE" || op == "SELF" || op == "GETFIELD" || op == "GETI" || op == "GETTABLE" || op == "LEN" ||
               op == "NOT" || op == "TESTSET") {
      if (i.b == slot || (op == "GETTABLE" && i.c == slot)) return false;
    } else if (op != "RETURN" && op != "GETUPVAL" && op != "GETTABUP" && op != "CALL" && op != "TAILCALL" &&
               op != "FORPREP" && op != "FORLOOP" && op != "CLOSE" && !op.starts_with("LOAD") && op != "LFALSESKIP")
      return false;
  }
  return true;
}

bool Specializations::Candidate::collect(const BCProto &p) {
  if (p.vararg || p.count > 256 || !p.count || p.params + p.upvalues > 6) return false;
  Vec<Input> fields;
  Vec<int> aliases(256, 256);
  Vec<bool> method(256, false);
  for (int j = 0; j < p.params; j++)
    aliases[j] = j;
  bool useful = false;
  for (int pc = 0; pc < p.count; pc++) {
    const auto &i = p.ops[pc];
    StringView op = i.name;
    StringAccess str;
    if ((op == "SELF" || op == "GETTABUP") && StringAccess::find(p, pc, str)) {
      if (strings.size() >= 8) return false;
      if (op == "SELF") {
        if (i.a + 1 >= p.stack || !text(aliases[i.b])) return false;
        aliases[i.a + 1] = aliases[i.b];
      }
      pc = str.fetch;
      method[p.ops[pc].a] = true;
      strings.push_back(std::move(str));
      useful = true;
      continue;
    }
    if (op == "MOVE") {
      aliases[i.a] = aliases[i.b];
      method[i.a] = method[i.b];
    } else if (op == "GETUPVAL") {
      aliases[i.a] = ~i.b;
      method[i.a] = false;
    } else if (op == "LEN") {
      if (!text(aliases[i.b])) return false;
      useful = true;
      continue;
    }
    if ((op == "CALL" || op == "TAILCALL") && method[i.a]) {
      if (i.a + 1 >= p.stack || !text(aliases[i.a + 1])) return false;
      method[i.a] = false;
      continue;
    }
    MathAccess access;
    if (op == "GETTABUP" && MathAccess::find(p, pc, access)) {
      if (maths.size() >= 8) return false;
      pc = access.fetch;
      maths.push_back(std::move(access));
      useful = true;
      continue;
    }
    if (!maths.empty() && (op == "CALL" || op == "TAILCALL")) continue;
    if (op == "TAILCALL" || op == "CALL") {
      recursive |= op == "CALL";
      int found = -1;
      for (int k = pc - 1; k >= 0; k--)
        if (p.ops[k].a == i.a && StringView(p.ops[k].name) == "GETUPVAL") {
          found = p.ops[k].b;
          break;
        }
      if (found < 0 || found >= p.upvalues || (self >= 0 && self != found)) return false;
      self = found;
      useful = true;
    } else if (op == "GETTABUP" || op == "GETFIELD" || op == "GETI" || op == "GETTABLE") {
      if (op == "GETTABUP" && i.b >= p.upvalues) return false;
      int source = op == "GETTABUP" ? ~i.b : aliases[i.b];
      if (source == 256) return false;
      int key = op == "GETTABLE" ? sequence_key : op == "GETI" ? -2 - i.c : i.c;
      if (key == sequence_key) sequence = true;
      useful = true;
      if (key >= 0 && bc_constant(&p, key).type != BC_STRING) return false;
      bool seen = false;
      for (auto &old : fields)
        if (old.source == source && old.key == key) seen = true;
      if (!seen) fields.push_back({source, key});
    } else if (op == "MOVE" || op == "LOADI" || op == "LOADF" || op == "LOADK" || op == "GETUPVAL" || op == "JMP" ||
               op == "RETURN" || op == "RETURN1" || op == "RETURN0" || op == "FORLOOP" || op == "EQ" || op == "EQK" ||
               op == "LT" || op == "LE" || op == "EQI" || op == "LTI" || op == "LEI" || op == "GTI" || op == "GEI" ||
               op.starts_with("MMBIN")) {
      continue;
    } else if (op == "LOADNIL" || op == "LOADTRUE" || op == "LOADFALSE" || op == "LFALSESKIP" || op == "CLOSE" ||
               op == "NOT" || op == "TESTSET" || op == "TEST" || op == "FORPREP" ||
               Arithmetic::decode(op) != Arithmetic::Invalid) {
      useful = true;
    } else return false;
  }
  for (int j = 0; j < p.params + p.upvalues; j++) {
    int source = j < p.params ? j : ~(j - p.params);
    if (self >= 0 && source == ~self) continue;
    bool library = false;
    for (auto &math : maths)
      if (math.source == source) library = true;
    for (auto &str : strings)
      if (str.source == source) library = true;
    if (library || contains(texts, source)) continue;
    if (source >= 0 && self < 0 && unreferenced(p, source)) {
      unused |= 1u << source;
      continue;
    }
    bool record = false;
    for (auto field : fields)
      if (field.source == source) {
        inputs.push_back(field);
        record = true;
      }
    if (!record) inputs.push_back({source, -1});
  }
  if (self >= 0 && (!texts.empty() || !fields.empty() || !strings.empty())) return false;
  if (recursive && (!maths.empty() || NumericFlow::decreasing_parameter(p) < 0)) return false;
  return useful && (!inputs.empty() || !texts.empty()) && inputs.size() <= 6;
}

unsigned Specializations::Candidate::conversions(const BCProto &p, const Scalar::Plan &plan, unsigned mask) {

  if (!plan.direct || !mask || p.params <= 3 || p.upvalues || !plan.tables.empty()) return 0;
  auto bit = [&](Scalar::Value v) -> unsigned {
    if (v.tag != Scalar::Float || v.id < 0) return 0;
    const auto &def = plan.steps[v.id];
    return def.action == Scalar::Parameter ? 1u << def.x.id : 0;
  };
  unsigned accepted = mask, used = 0;
  for (const auto &s : plan.steps) {
    if (s.action == Scalar::Parameter || s.action == Scalar::Literal || s.action == Scalar::BeginLoop ||
        s.action == Scalar::EndLoop)
      continue;
    if (s.action != Scalar::Calculate && s.action != Scalar::Carry && s.action != Scalar::Merge) return 0;
    auto x = bit(s.x), y = bit(s.y);
    if (!(x | y)) continue;
    used |= x | y;
    if (s.action == Scalar::Calculate && s.calc == Arithmetic::RealDiv) continue;
    if (s.action != Scalar::Calculate ||
        (s.calc != Arithmetic::Add && s.calc != Arithmetic::Sub && s.calc != Arithmetic::Mul))
      accepted &= ~(x | y);
    if (s.y.tag != Scalar::Float || y) accepted &= ~x;
    if (s.x.tag != Scalar::Float || x) accepted &= ~y;
  }
  for (const auto &loop : plan.loops) {
    if (loop.iterator || !loop.fields.empty() || !loop.producer_carries.empty()) return 0;
    accepted &= ~(bit(loop.first) | bit(loop.last) | bit(loop.stride));
    for (int j = 0; j < loop.base; j++)
      if (loop.header[j].id != loop.before[j].id) accepted &= ~bit(loop.back[j]);
  }
  for (auto result : plan.results)
    accepted &= ~bit(result);
  return accepted & used;
}

void Specializations::Candidate::analyze(const BCProgram &bc, int index, int &remaining, const Feedback &feedback,
                                         bool local_heap, const CallSites &calls) {
  const auto &p = bc.protos[index];
  if (unary.analyze(p)) {
    use_unary = true;
    return;
  }
  if (remaining <= 0) return;
  records = local_heap && p.params && record_body(p);
  if (records) {
    for (int j = 0; j < p.params; j++)
      inputs.push_back({j, -1});
  } else if (!collect(p)) return;
  unsigned combinations = 1u << inputs.size();
  auto order = feedback.preferred(index, -1, inputs.size());
  bool positional = inputs.size() == size_t(p.params);
  for (size_t j = 0; j < inputs.size(); j++)
    positional &= inputs[j].source == int(j) && inputs[j].key == -1;
  if (positional) {
    inferred = calls.masks[index];
    for (auto mask : inferred)
      if (!contains(order, mask)) order.push_back(mask);
    loop_signature = CallSites::loop_signature(p);
    if (loop_signature && !contains(order, loop_signature)) order.push_back(loop_signature);
  }
  for (unsigned mask = 0; mask < combinations; mask++) {
    if (inputs.size() > 3 && mask && mask != combinations - 1) continue;
    if (!contains(order, mask)) order.push_back(mask);
  }
  for (unsigned mask : order) {
    bool borrowed = !texts.empty() || sequence;
    Scalar::Plan plan;
    if (!borrowed) plan = Scalar::Plan(bc, index, inputs, mask);
    if (records && (!plan.direct || !plan.buffers.empty())) continue;
    NumericFlow flow;
    flow.self = self;
    if (!maths.empty() || borrowed) {
      flow.maths = maths;
      flow.sources = inputs;
    }
    flow.strings = strings;
    flow.texts = texts;
    int cost = int(inputs.size() * 3 + 8);
    if (!plan.direct) {
      Vec<Ty> types;
      flow.mapped = borrowed || unused;
      for (unsigned j = 0; j < inputs.size(); j++) {
        if (inputs[j].key != -1) flow.mapped = true;
        types.push_back(mask & (1u << j) ? Ty::F64 : Ty::I64);
      }
      if (flow.mapped) flow.sources = inputs;
      if (recursive ? !flow.analyze_recursion(p, types, self) : !flow.analyze(p, types, true)) continue;
      cost += flow.cost;
    } else cost += int(plan.steps.size());
    if (cost > remaining) continue;
    remaining -= cost;
    unsigned flexible = positional ? conversions(p, plan, mask) : 0;
    variants.push_back({mask, std::move(plan), std::move(flow), flexible});
  }
}

}
