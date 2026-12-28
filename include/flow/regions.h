#pragma once

#include "flow/feedback.h"
#include "flow/graph.h"

namespace Flua::AOT {

struct LoopRegions {
  struct Variant {
    unsigned floating;
    NumericFlow body;
  };
  struct Site {
    int first, exit;
    bool ordinary = false, iterator = false;
    bool local_heap = false, records = false;
    Vec<Input> inputs;
    Vec<int> outputs;
    Vec<Variant> variants;
    Vec<Callee> callees;
    Vec<MathAccess> maths;
    Vec<StringAccess> strings;
    Vec<int> texts;
    bool text(int source);
    int stack_needed = 0, invariant_end = 0;
    int updated_fields = 0;
    bool unicode = false;

    bool unicode_call(const BCProto &p, int base) const;

    void add(int source);
    void field(int source, int key, int owner, int capture = -1, bool store = false);

    bool check_stores(const BCProto &p);
    bool add_call(const BCProgram &bc, int index, int pc, const Vec<int> &aliases);
    bool collect(const BCProgram &bc, int index);
    bool analyze(const BCProgram &bc, int index, int &remaining, const Feedback &feedback);
    void emit(Emitter &out, BB *after);
  };
  Vec<Site> sites;
  void analyze(const BCProgram &bc, int index, int &budget, const Feedback &feedback, bool local_heap);
  void emit(int pc, Emitter &out, Vec<BB *> &blocks);
  void explain(const BCProto &p, int index) const;
};

}
