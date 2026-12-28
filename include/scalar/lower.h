#pragma once

#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

struct Lowering {
  const Plan &plan;

  bool needs(StringView name) const;
  void guard_inputs(Emitter &out, BB *fallback) const;
  Vec<Node *> lower_steps(Emitter &out) const;
  void lower(IR::Module &m) const;

private:
  static StringView helper_name(const Step &step);
  Node *lower_predicate(Emitter &out, const Step &s, const Vec<Node *> &values) const;
  Node *lower_flow(Emitter &out, const FlowCall &call, Vec<IR::Function *> &functions, const Vec<Node *> &values) const;
  Node *lower_text(Emitter &out, const TextOperation &op, const Vec<Node *> &values, const Vec<Node *> &storage,
                   const Vec<Node *> &lengths, Vec<Node *> &counts, Vec<SearchResult> &matches) const;
  Node *lower_format(Emitter &out, const TextOperation &op, const Vec<Node *> &values, const char *suffix) const;
  void write_value(Emitter &out, Value x, const Vec<Node *> &values) const;
  void release_text(Emitter &out, const Vec<Node *> &values) const;
  Node *lower_dictionary(Emitter &out, const Step &s, const Vec<Node *> &values, const Vec<Node *> &storage) const;
  void init_scan(Emitter &out, LoopIR &loop, const Scan &scan, const Vec<Node *> &values) const;
  Node *locate(Emitter &out, int index, SearchResult &result, Node *subject, Node *n, Node *init, Node *needle,
               Node *length) const;
  Node *position(Emitter &out, const SearchResult &result, int index, int slot) const;
  Node *borrowed_capture(Emitter &out, const SearchResult &match, const Borrow &view, bool size) const;
  Node *lower_default_capture(Emitter &out, const Borrow &view, const Vec<Node *> &values, bool size) const;
  static Node *scratch(Emitter &out, size_t slots);
  IR::Function *replacement_body(IR::Module &m, const Replacement &sub) const;
  Node *lower_replacement(Emitter &out, int index, Node *input, Node *size, Node *limit, bool only_size,
                          Vec<Node *> &counts) const;
  IR::Function *compile_matcher(IR::Module &m, const Scan &scan) const;
};

}
