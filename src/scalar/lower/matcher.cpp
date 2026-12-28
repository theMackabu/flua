#include "scalar/lower.h"

namespace Flua::AOT::Scalar {

IR::Function *Lowering::compile_matcher(IR::Module &m, const Scan &scan) const {
  auto name = "lua_proto_match_" + std::to_string(m.funcs.size());
  auto *f = function(m, name, {IR::ptr_ty, Ty::I64, Ty::I64, IR::ptr_ty});
  f->ret_ty = Ty::I64;
  Emitter code(m, f);
  Node *subject = code.args[0], *limit = code.args[1], *cursor = code.args[2], *result = code.args[3];
  Vec<Node *> masks;
  for (auto &atom : scan.atoms) {
    const auto *k = plan.known(atom.mask);
    masks.push_back(code.bytes(k->bytes, k->length));
  }
  auto *match = helper(m, "flua_scan");
  BB *search = f->new_block(), *miss = f->new_block(), *probe = f->new_block();
  BB *retry = scan.anchored ? miss : f->new_block();
  code.b().branch(nullptr, search);
  code.here = search;
  auto *at = scan.anchored ? cursor : code.b().make(Op::Phi, Ty::I64, {cursor});
  auto *first =
    scan.anchored || scan.atoms[0].optional ? at : code.call(match, {subject, limit, masks[0], at, code.integer(0)});
  code.b().branch(code.b().cmp(Op::Ult, first, limit), probe, miss);
  code.here = miss;
  code.ret(limit);
  code.here = probe;
  Vec<Node *> ends;
  Node *current = first;
  Node *advance = nullptr;
  BB *failure = retry;
  for (size_t j = 0; j < scan.atoms.size(); ++j) {
    auto &atom = scan.atoms[j];
    auto ir = code.b();
    Node *high = limit;
    if (!atom.repeated) {
      auto *in_bounds = ir.cmp(Op::Ult, current, limit);
      high = ir.select(in_bounds, ir.offset(current, 1), limit);
    }
    auto *next = code.call(match, {subject, high, masks[j], current, code.integer(1)});
    auto *found = ir.cmp(Op::Ne, current, next);
    if (!j && !scan.anchored) advance = ir.select(found, next, ir.offset(first, 1));
    if (!atom.optional) {
      auto *more = f->new_block();
      ir.branch(found, more, failure);
      code.here = more;
    }
    if (atom.retry) {
      auto *low = atom.optional ? current : code.b().offset(current, 1);
      auto *body = f->new_block();
      auto *again = f->new_block();
      auto *adjust = f->new_block();
      code.b().branch(nullptr, body);
      code.here = body;
      current = code.b().make(Op::Phi, Ty::I64, {atom.minimal ? low : next});
      code.here = again;
      auto *more = atom.minimal ? code.b().cmp(Op::Ult, current, next) : code.b().cmp(Op::Ugt, current, low);
      code.b().branch(more, adjust, failure);
      code.here = adjust;
      current->ops.push_back(code.b().offset(current, atom.minimal ? 1 : -1));
      code.b().branch(nullptr, body);
      code.here = body;
      failure = again;
    } else if (!atom.minimal) current = next;
    ends.push_back(current);
  }
  if (scan.at_end) {
    auto *accept = f->new_block();
    code.b().branch(code.b().cmp(Op::Eq, current, limit), accept, failure);
    code.here = accept;
  }
  for (size_t j = 0; j < ends.size(); ++j)
    code.b().store(Ty::I64, code.b().offset(result, 8 * j), ends[j]);
  code.ret(first);
  if (!scan.anchored) {
    code.here = retry;
    at->ops.push_back(advance);
    code.b().branch(nullptr, search);
  }
  code.done();
  return f;
}

}
