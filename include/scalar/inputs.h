#pragma once

#include "scalar/values.h"

namespace Flua::AOT::Scalar {

struct Dumped {
  int proto;
  bool stripped;
};

struct Request {
  enum Kind { Numeric, Presence, MemoryError } kind = Numeric;
  i64 index = 0;
  bool exact = false, has_default = false;
  int radix = 0;
  String fallback;

  bool text_test() const;
  bool same(const Request &b) const;
};

struct Assumption {
  Request request;
  Tag type;
  i64 maximum = 0x7fffffffffffffffLL;
  i64 minimum = -0x7fffffffffffffffLL - 1;
  bool valid_utf8 = false, bounded_digits = false;
};

struct FieldInput {
  int source, key;
  Value value;
};

}
