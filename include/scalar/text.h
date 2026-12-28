#pragma once

#include "scalar/values.h"

namespace Flua::AOT::Scalar {

struct Scan {
  struct Atom {
    Value mask;
    bool repeated, optional;
    int base;
    bool minimal = false, retry = false;
  };
  struct Capture {
    int first, last;
    bool position;
  };
  Value subject;
  Vec<Atom> atoms;
  Vec<Capture> groups;
  bool used = false, utf8 = false, implicit = false;
  int parent = -1;
  bool lines = false, keep_break = false;
  bool anchored = false, at_end = false;
  bool single_class() const;
};

struct Borrow {
  int loop;
  Value start;
  int minimum;
  int base;
  bool bounded;
  int query = -1, group = -1;
  Value owner, fallback;
};

struct Replacement {
  struct Part {
    int group;
    String text;
  };
  Scan pattern;
  Vec<Part> parts;
};

struct Search {
  Scan pattern;
};

struct SearchResult {
  Node *success = nullptr;
  Node *subject = nullptr;
  Vec<Node *> offsets;
};

enum TextKind {
  JoinText,
  Upper,
  Lower,
  Reverse,
  Slice,
  Repeat,
  RenderInt,
  RenderFloat,
  FormatInt,
  FormatFloat,
  FormatString,
  Quote,
  JoinArray,
  Replace,
  CompareText,
  Locate,
  GetByte,
  SliceSize,
  SliceOffset,
  CheckedByte,
  ParseSpan,
  ParseInteger,
  Codepoints
};

struct TextOperation {
  TextKind kind;
  Value a, b, c;
  int search = -1;
};

}
