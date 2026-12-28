#pragma once

#include "scalar/values.h"

namespace Flua::AOT::Scalar {

struct Plan;

struct Loop {
  struct FieldCarry {
    int table;
    String key;
    Value before, header, back;
  };
  int base, end, index;
  Value first, last, stride;
  Vec<Value> before, header, back;
  Vec<Pair<Value, Value>> producer_carries;
  Vec<FieldCarry> fields;
  Vec<int> replaced;
  int parent = -1;
  int local_base = 0;
  int scan = -1;
  Value subject;
  Vec<int> initialize;
  Vec<int> builders;
  Vec<int> observed;
  bool may_skip = false, iterator = false, conditional = false;
  bool lines = false, keep_break = false;
  int dictionary = -1;
};

struct LoopIR {
  BB *header = nullptr, *exit = nullptr;
  Node *limit = nullptr;
  Node *subject = nullptr, *mask = nullptr, *after_match = nullptr, *codepoint = nullptr;
  IR::Function *matcher = nullptr;
  Node *reader = nullptr;
  Node *dictionary = nullptr;
  Node *boundaries = nullptr;
  int n_atoms = 0;
  Node *seek(Emitter &out, Node *from);
  Node *boundary(Emitter &out, int index);
  bool repeated = false;
  Node *scan(Emitter &out, Node *pos, int consume);
  Node *measure(Emitter &out, Node *pos);
  Node *begin(Emitter &out, const Loop &l, const Vec<Node *> &values, i64 stride);
  void finish(Emitter &out, const Loop &l, const Vec<Node *> &values, i64 stride);
};

struct SaveLoop {
  int &slot;
  int saved;
  SaveLoop(int &slot, int next);
  ~SaveLoop();
};

struct Drive {
  Value thread;
  int call;
  bool status;
  Vec<Value> args;
};

struct Diamond {
  struct Field {
    int table;
    String key;
    Value before, first;
  };
  struct Fork {
    struct Refined {
      int slot;
      Value yes, no;
    };
    int split, join;
    bool alternate = false;
    Vec<Value> before, first;
    Vec<Field> fields;
    Vec<Refined> facts;

    int boundary() const;
    void remember(int table, const String &key, Value before);
  };
  Vec<Fork> stack;
  bool open() const;

  int local_exit(const BCProto &p, int dest) const;
  bool begin(Plan &plan, const BCProto &p, int &pc, const Vec<Value> &r, Op test, Value x, Value y);

  bool present(Plan &plan, const BCProto &p, int &pc, Vec<Value> &r, Value tested);

  bool store(Plan &plan, int active, Value table, Value key, Value value);

  bool advance(Plan &plan, int &pc, Vec<Value> &r, int top);
};

struct DiamondIR {
  BB *other = nullptr, *join = nullptr;
  void begin(Emitter &out, const Step &s, const Vec<Node *> &values);
};

}
