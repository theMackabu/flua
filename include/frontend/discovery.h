#pragma once

#include "frontend/bytecode.h"
#include "support/containers.h"

namespace Flua {

struct SourceScan {
  enum Kind { Other, Text, Require, Load, LoadFile, DoFile, PCall, XPCall };
  struct Origin {
    Kind kind = Other;
    StringView text;
  };
  struct Request {
    Kind kind;
    StringView key;
    int line;
    bool optional;
  };
  struct Scope {
    Vec<Origin> captures;
    Vec<int> writes;
    Vec<int> escaped_writes;
  };
  Vec<Request> requests;

  static Origin global(BCConstant name);

  void call(const BCIns &i, const Vec<Origin> &slots);

  static void mark_jump(Vec<int> &join, int pc, const BCIns &i);

  static void mark_mutable(const BCProgram &unit, Vec<Scope> &scopes, int n, int slot);

  explicit SourceScan(const BCProgram &unit);
};

}
