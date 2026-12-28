#pragma once

#include "aot/emitter.h"
#include "flow/inputs.h"

namespace Flua::AOT {

struct InputGuard {
  Vec<Node *> slots, kinds;
  Node *signature;
  InputGuard(Emitter &out, const Vec<Input> &inputs, int pc = -1);
  Node *match(Emitter &out, unsigned floating, unsigned convertible = 0) const;
  Node *number(Emitter &out, unsigned j) const;
};

}
