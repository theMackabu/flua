#pragma once

#include "aot/arithmetic.h"

namespace Flua::AOT {

struct MathAccess {
  int source, table, field, load, fetch;
  Arithmetic::Kind kind;
  String name;

  static bool find(const BCProto &p, int pc, MathAccess &result);
  Node *check(Emitter &out) const;
};

}
