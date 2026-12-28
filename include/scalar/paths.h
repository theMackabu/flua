#pragma once

#include "scalar/plan.h"

namespace Flua::AOT {

struct ProgramPlan {
  using Fact = Scalar::Assumption;
  struct Path {
    int leaf = -1;
    Scalar::Request request;
    int nil = -1, integer = -1, number = -1;
  };
  Scalar::Plan root;
  Vec<Path> tree;
  Vec<Scalar::Plan> versions;
  int cost = 0;
  bool specialized = false, conditional = false;
  explicit ProgramPlan(const Bundle &bundle, bool force_runtime);
  const Scalar::Plan &report() const;
  int expand(Scalar::Plan &plan, const Vec<Fact> &facts);
  bool needs(StringView name) const;
  void emit(Emitter &out, int index, BB *fallback_entry) const;
  void lower(IR::Module &m) const;
};

}
