#pragma once

#include "aot/emitter.h"

namespace Flua::AOT {

struct StringAccess {
  int source, table, field, load, fetch;
  bool length;
  int owner = 256;
  static bool find(const BCProto &p, int pc, StringAccess &entry);
  Node *check(Emitter &out) const;
};

}
