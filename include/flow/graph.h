#pragma once

#include "flow/inputs.h"
#include "flow/math_guard.h"
#include "flow/records.h"
#include "flow/string_guard.h"

namespace Flua::AOT {

struct NumericFlow {
  enum Progress { Unrelated, Initial, Decreased };
  enum Kind {
    Unknown,
    Integer,
    Number,
    Boolean,
    Nil,
    Function,
    Record,
    MathLibrary,
    MathFunction,
    Temporary,
    StringTable,
    StringMethod,
    StringData
  };
  struct Value {
    Kind kind = Unknown;
    Node *node = nullptr;
    bool nonzero = false;
    int source = 256;
    Progress progress = Unrelated;
    bool numeric() const;
    Ty type() const;
  };
  using State = Vec<Value>;
  const BCProto *proto = nullptr;
  Vec<State> input;
  State args;
  Vec<int> pending;
  Vec<u8> queued;
  bool guarded = false, compares_mixed = false;
  bool useful = false, returns = false;
  Ty result = Ty::None;
  int cost = 0;
  unsigned known_nonzero = 0;
  int entry = 0, exit = -1, self = -1, iterator = -1;
  Vec<Input> sources;
  bool field_state = false, unicode = false;
  bool mapped = false;
  int field_slot(int index) const;
  int state_size() const;
  Vec<Callee> callees;
  Vec<MathAccess> maths;
  Vec<StringAccess> strings;
  Vec<int> texts;
  RecordLayout records;
  Vec<int> outputs;
  int inline_owner = 256, wanted = 0;
  bool region() const;
  static constexpr int max_rank = 128;
  int rank = -1;
  bool recursive() const;

  static int decreasing_parameter(const BCProto &p);

  bool analyze_recursion(const BCProto &p, const Vec<Ty> &types, int capture);

  bool recur(const BCIns &i, State &r, bool tail);

  Value lookup(int source) const;

  Emitter *out = nullptr;
  Vec<BB *> blocks;
  BB *miss = nullptr;
  bool join(int pc, const State &incoming, bool returning = false);
  bool go(int pc, const State &s);
  bool split(Node *cond, int yes, const State &on_true, int no, const State &on_false);
  Value integer(i64 n);
  Value real(double n);
  Value boolean(bool value);
  Value constant(int k, const BCProto *pool = nullptr);
  Value floating(Value x);
  bool check_nonzero(Value v);
  bool calculate(Arithmetic::Kind k, Value x, Value y, Value &dest);
  bool compare(StringView name, Value x, Value y, Node *&cond);
  bool test(int pc, State &r);
  bool prepare(int pc, State &r);
  bool latch(int pc, State &r);
  bool finish(const State &r, int a, int n);
  bool commit(const State &r);
  bool element(Value object, Value key, Value &dest);
  bool record_assign(const BCProto &p, int &pc, State &r, const RecordLayout &layout);
  bool assign(const BCProto &p, int &pc, State &r, int owner, const RecordLayout &layout);
  bool inline_call(const BCIns &i, State &r);
  Value string_length(Value text);
  bool string_call(const BCIns &i, State &r, bool tail);

  bool math_call(const BCIns &i, State &r, bool tail);
  bool iterate(int pc, State &r);
  bool transfer(int pc, State r);
  State initial() const;
  bool analyze(const BCProto &p, const Vec<Ty> &types, bool dynamic);
  bool propagate(const State &start, int span);
  void emit(Emitter &code, const Vec<Node *> *external = nullptr);
  void emit_blocks(Emitter &code, const State &incoming);
};

}
