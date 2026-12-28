#pragma once

#include "flow/feedback.h"
#include "scalar/paths.h"
#include "yyjson.h"

namespace Flua {

struct Profile {
  struct FunctionCounts {
    u64 entries = 0, fast = 0, loops = 0, fast_loops = 0;
  };
  struct Site {
    int id, pc;
    String types;
    bool operator<(const Site &other) const {
      if (id != other.id) return id < other.id;
      if (pc != other.pc) return pc < other.pc;
      return types < other.types;
    }
  };
  struct Sample {
    Site site;
    u64 count;
  };
  OrderedMap<int, FunctionCounts> totals;
  OrderedMap<u64, u64> direct;
  OrderedMap<Site, u64> counts;
  Vec<Sample> ranked;
  u64 runs = 0, direct_runs = 0, transfers = 0, inherited = 0, dropped = 0;
  u64 allocated = 0, released = 0, live = 0, peak = 0;

  const char *invalid_field = nullptr;
  bool counter(yyjson_val *object, const char *key, u64 &total);
  bool record(const Bundle &bundle, yyjson_val *event);
  bool load(const Bundle &bundle, const String &key, const Vec<String> &paths);
  bool train(AOT::Feedback &feedback) const;
  void show(const Bundle &bundle, const AOT::ProgramPlan &paths, bool forced) const;
};

}
