#pragma once

#include "flow/graph.h"
#include "scalar/values.h"

namespace Flua::AOT::Scalar {

struct FlowBody {
  int proto;
  Vec<Ty> types;
  NumericFlow graph;
};

struct FlowCall {
  int body;
  Vec<Value> args;
};

struct Backedge {
  NumericFlow graph;
  Vec<Value> inputs;
};

}
