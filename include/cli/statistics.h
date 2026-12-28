#pragma once

#include "aot/ir.h"
#include "frontend/bundle.h"
#include <chrono>

namespace Flua {

struct Statistics {
  using Clock = std::chrono::steady_clock;
  Clock::time_point start, parsed, analyzed, lowered, compiled;
  bool enabled;
  explicit Statistics(bool active);
  Clock::time_point now() const;
  static double ms(Clock::time_point first, Clock::time_point last);
  size_t code_bytes = 0, functions = 0, ir_ops = 0;
  enum Origin { Program, Helpers, LinkedC, System, Groups };
  struct Body {
    String name;
    size_t bytes;
    Origin group;
  };
  size_t sizes[Groups] = {};
  Vec<Body> largest;
  static Origin origin(const IR::Function &f);
  void record(const IR::Function &f);
  void ir(const IR::Module &m);
  void code(const IR::Module &m);
  void show(const char *path, const Bundle &bundle, const char *mode, bool loader, bool summary);
};

}
