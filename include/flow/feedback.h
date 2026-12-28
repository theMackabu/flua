#pragma once

#include "frontend/bundle.h"

namespace Flua::AOT {

struct Feedback {
  struct Hint {
    int function, pc;
    unsigned count, mask;
  };
  Vec<Hint> hints;
  String key;

  static String identify(const Bundle &bundle);
  Vec<unsigned> preferred(int index, int pc, size_t count) const;
};

}
