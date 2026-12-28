#pragma once

#include "flow/callsites.h"
#include "flow/guards.h"
#include "flow/regions.h"
#include "scalar/plan.h"

namespace Flua::AOT {

struct Specializations {
  struct Variant {
    unsigned floating;
    Scalar::Plan body;
    NumericFlow flow;
    unsigned convertible = 0;
    Ty type(unsigned j) const;
  };
  struct Candidate {
    Numeric unary;
    bool use_unary = false;
    int self = -1;
    bool recursive = false;
    bool records = false;
    Vec<unsigned> inferred;
    unsigned loop_signature = 0;
    Vec<Input> inputs;
    Vec<MathAccess> maths;
    Vec<StringAccess> strings;
    Vec<int> texts;
    bool sequence = false;
    unsigned unused = 0;
    Vec<Variant> variants;

    bool text(int source);

    static bool unreferenced(const BCProto &p, int slot);

    bool collect(const BCProto &p);

    static unsigned conversions(const BCProto &p, const Scalar::Plan &plan, unsigned mask);

    void analyze(const BCProgram &bc, int index, int &remaining, const Feedback &feedback, bool local_heap,
                 const CallSites &calls);

    void emit_body(Emitter &out, Variant &variant, const InputGuard &guard, const Vec<Node *> &lengths, BB *general);

    void emit(Emitter &out);
  };

  Vec<Candidate> entries;
  Vec<LoopRegions> regions;
  void analyze(const BCProgram &bc, const Feedback &feedback, bool local_heap);
  void emit(int j, Emitter &out);
  void explain(const BCProgram &bc) const;
};

}
