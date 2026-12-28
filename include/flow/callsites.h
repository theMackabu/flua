#pragma once

#include "frontend/bytecode.h"
#include "support/containers.h"

namespace Flua::AOT {

struct CallSites {
  Vec<Vec<unsigned>> masks;
  static constexpr int unknown = -1, integer = -2, number = -3, convert = -4, math_table = -5, to_int = -6;

  static unsigned loop_signature(const BCProto &p);

  void record(const BCProgram &bc, const BCIns &call, const Vec<int> &r);

  explicit CallSites(const BCProgram &bc);
};

}
