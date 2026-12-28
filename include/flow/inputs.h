#pragma once

#include "frontend/bytecode.h"
#include "support/containers.h"

namespace Flua::AOT {

constexpr int sequence_key = -1024;
struct Input {
  int source, key;
  int owner = 256;
  int capture = -1;
  bool stored = false;
};
struct Callee {
  int source, id;
  const BCProto *body;
  bool records = false;
};

}
