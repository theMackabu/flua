#pragma once

#include "aot/numeric.h"

namespace Flua::AOT {

struct LoopRegions;
IR::Function *helper(IR::Module &m, const String &name);

IR::Function *function(IR::Module &m, const String &name, std::initializer_list<Ty> params);

struct Emitter {
  IR::Module &m;
  IR::Function &f;
  BB *here;
  Vec<Node *> args;
  Emitter(IR::Module &mod, IR::Function *fn);
  IRBuilder b();
  Node *bytes(const char *ptr, size_t count);
  Node *integer(int n);
  Node *call(IR::Function *to, std::initializer_list<Node *> values);
  Node *call_range(IR::Function *to, Span<Node *const> values);
  void ret(Node *v);
  void done();
  Vec<BB *> entries(Node *selector, int count, const BCProto *synchronous = nullptr);
  IR::Function *numeric_body(const Numeric &n, Ty ty, const String &name);
  void numeric(const Numeric &n, Node *kind, Ty ty);
  Node *operation(const BCIns &op, int pc, bool trace = true);
  int array_block(const BCProto &p, int pc, int end, const Vec<BB *> &blocks, Vec<Node *> &calls);
  void proto(const BCProto &p, LoopRegions &regions, bool synchronous, bool speed);
};

}
