#pragma once

#include "frontend/bundle.h"

namespace Flua {

struct Libraries {
  bool all = true;
  bool loader = true;
  bool coroutines = false;
  bool observable_heap = false;
  bool can_remove_allocations() const;
  String defines;
  String names = "base, string";

  bool enable(StringView kind, StringView name);

  void use_field(StringView key, bool global);

  static bool consumes_table(const BCProto &p, int pc);

  static bool closed_load(const Bundle &bundle, const BCProto &p, int pc, StringView loader);

  void analyze(const Bundle &bundle);
};

}
