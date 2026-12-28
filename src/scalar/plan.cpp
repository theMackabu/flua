#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::exhausted() const {
  return budget < 0 || backedges > 4096 || steps.size() > 65536;
}

Value Plan::integer(i64 n) {
  return literal({BC_INT, n});
}

Plan::Plan(const Bundle &units, bool force_runtime, const Vec<Assumption> &facts)
    : program(&units.image), bundle(&units), assumptions(facts) {
  if (force_runtime) return;
  analyze();
  for (int limit : {8, 64, 256}) {
    if (direct || split_input || !retryable || exhausted()) break;
    Plan candidate(units, limit, facts);
    candidate.attempts = attempts + 1;
    *this = std::move(candidate);
  }
  if (!direct && !split_input && maybe_missing && !exhausted()) {
    request.index = optional_index;
    request.kind = Request::Presence;
    split_input = true;
  }
}

Plan::Plan(const Bundle &units, int limit, const Vec<Assumption> &facts)
    : program(&units.image), expansion_limit(limit), bundle(&units), assumptions(facts) {
  analyze();
}

Plan::Plan(const BCProgram &bc, int index, const Vec<Input> &inputs, unsigned mask) : program(&bc) {
  const auto &p = bc.protos[index];
  Lambda root{index, {}};
  Vec<Value> parameters(p.params);
  for (int i = 0; i < p.upvalues; i++) {
    root.cells.push_back(i);
    bindings.push_back({nullptr, {}});
  }
  for (unsigned j = 0; j < inputs.size(); j++) {
    auto input = inputs[j];
    Value v = emit(Parameter, {Unknown, int(j)}, {}, (mask >> j) & 1 ? Float : Int);
    if (input.key != -1) {
      field_inputs.push_back({input.source, input.key, v});
      v = {Record, input.source};
    }
    if (input.source < 0) bindings[~input.source].saved = v;
    else parameters[input.source] = v;
  }
  closures.push_back(std::move(root));
  budget = 512;
  if (!frame(0, parameters, results) || results.empty() || results.size() > 4 || steps.size() > 256) return;
  for (auto result : results)
    if (!result.number()) return;
  direct = true;
}

void Plan::analyze() {
  make_chunk(0);
  Vec<Value> ignored;
  if (!frame(0, {}, ignored)) return;
  if (gc_running && !finalizers.empty() && !rooted_shutdown) {
    decline("The time of finalization can depend on automatic collection.");
    return;
  }
  direct = run_finalizers(finalizers) && schedule_text_drops();
}

Value Plan::literal(BCConstant k) {
  Tag type = k.type == BC_INT       ? Int
             : k.type == BC_FLOAT   ? Float
             : k.type == BC_STRING  ? Bytes
             : k.type == BC_BOOLEAN ? Bool
             : k.type == BC_NIL     ? Nil
                                    : Unknown;
  steps.push_back({Literal, {}, {}, k});
  return {type, int(steps.size()) - 1};
}

Value Plan::emit(Action op, Value x, Value y, Tag type) {
  steps.push_back({op, x, y, {}});
  return {type, int(steps.size()) - 1};
}

const BCConstant *Plan::known(Value v) const {
  if (!v.scalar() || v.id < 0 || steps[v.id].action != Literal) return nullptr;
  return &steps[v.id].literal;
}

}
