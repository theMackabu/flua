#pragma once

#include "scalar/values.h"

namespace Flua::AOT::Scalar {

struct ArrayMove {
  i64 first, dest;
};

struct Buffer {
  int table, length;
  Tag tag;
  bool heap;
  int filling = -1;
  Vec<Value> initial;
  Value bound;
  bool dynamic() const;
  int width() const;
  Ty memory() const;
  Node *extent(Emitter &out, const Vec<Node *> &values) const;
  Node *allocate(Emitter &out, const Vec<Node *> &values, Node *count) const;
  Node *address(IRBuilder ir, Node *base, Node *index) const;
};

struct Column {
  String name;
  int buffer;
};

struct RowLayout {
  int sequence, metatable;
  Vec<Column> columns;
  UnorderedMap<int, int> views;
};

struct RowView {
  int layout;
  Value index;
};

struct IndexForm {
  int loop = -1, sign = 0, extents = 0;
  i64 shift = 0;
  bool raw_bound = false;
};

struct Growing {
  int table;
  Tag tag = Unknown;
  int writes = 0;
  bool finished = false;
};

struct LengthRead {
  int loop, writes;
};

struct DropSchedule {
  Vec<int> at, next;
  int arrays;
  DropSchedule(const Vec<Step> &steps, const Vec<Buffer> &buffers, size_t dictionaries);
  void release(Emitter &out, const Vec<Node *> &storage, size_t pos) const;
};

}
