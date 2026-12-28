#pragma once

#include "aot/ir.h"

namespace Flua::AOT {

struct Numeric {
  struct Step {
    String op;
    int lhs, rhs;
  };
  Vec<Step> steps;
  int limit = 0, self = -1, result = -1;
  bool early = false, constant_base = false;
  int base_value = 0;
  int emit(const String &op, int a = 0, int b = 0);
  bool analyze(const BCProto &p);
};

}
