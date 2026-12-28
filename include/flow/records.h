#pragma once

#include "frontend/bytecode.h"
#include "support/containers.h"

namespace Flua::AOT {

bool record_body(const BCProto &p);

struct RecordLayout {
  Vec<int> sites, keys;
  void use(int key);
  int slots() const;
  bool prepare(const BCProto &p, int first, int end);
  int base(int pc, int stack) const;
  int offset(int base, int key) const;
};

}
