#include "aot/emitter.h"
#include "ir/cfg.h"
#include "ir/passes.h"

namespace Flua::AOT {

IRBuilder Emitter::b() {
  return IRBuilder(f, here);
}

Node *Emitter::integer(int n) {
  return b().constant(Ty::I32, n);
}

Node *Emitter::call(IR::Function *to, std::initializer_list<Node *> values) {
  return call_range(to, {values.begin(), values.size()});
}

void Emitter::ret(Node *v) {
  b().make(Op::Ret, Ty::None, {v});
}

IR::Function *helper(IR::Module &m, const String &name) {
  auto *f = IR::find_function(m, name.c_str());
  if (!f) Ftl::fatal("missing Lua helper {}", name);
  return f;
}

IR::Function *function(IR::Module &m, const String &name, std::initializer_list<Ty> params) {
  auto *f = Ftl::arena().make<IR::Function>();
  f->user_body = true;
  f->name = name;
  f->ret_ty = Ty::I32;
  for (auto t : params)
    f->params.push_back(t);
  m.funcs.push_back(f);
  return f;
}

Emitter::Emitter(IR::Module &mod, IR::Function *fn) : m(mod), f(*fn), here(f.new_block()) {
  for (size_t j = 0; j < f.params.size(); j++) {
    auto *v = b().make(Op::Arg, f.params[j]);
    v->imm = j;
    args.push_back(v);
  }
}

Node *Emitter::bytes(const char *ptr, size_t count) {
  auto *addr = b().make(Op::StrAddr, IR::ptr_ty);
  addr->imm = m.strings.size();
  m.strings.push_back(String(ptr, count));
  m.string_used.push_back(true);
  return addr;
}

Node *Emitter::call_range(IR::Function *to, Span<Node *const> values) {
  auto *c = b().make(Op::Call, to->ret_ty);
  c->callee = to;
  for (auto *v : values) {
    if (c->ops.size() >= to->params.size() || to->params[c->ops.size()] != v->ty)
      Ftl::fatal("bad native argument for {}", to->name);
    c->ops.push_back(v);
  }
  if (c->ops.size() != to->params.size()) Ftl::fatal("bad native arity for {}", to->name);
  return c;
}

void Emitter::done() {
  IR::verify(f);
  IR::compute_rpo(f);
  IR::verify(f);
  IR::compute_dominators(f);
  IR::verify_dominance(f, "FLua lowering");
}

IR::Function *Emitter::numeric_body(const Numeric &n, Ty ty, const String &name) {
  bool fp = ty == Ty::F64;
  String suffix = fp ? "f64" : "i64";
  auto *body = function(m, name + "_" + suffix, {ty});
  body->ret_ty = ty;
  Emitter out(m, body);
  auto *x = out.args[0];
  if (n.early) {
    BB *base = body->new_block(), *rest = body->new_block();
    Node *test = out.b().cmp(Op::Slt, x, out.b().constant(Ty::I64, n.limit));
    out.b().branch(test, base, rest);
    out.here = base;
    out.ret(n.constant_base ? out.b().constant(Ty::I64, n.base_value) : x);
    out.here = rest;
  }
  Vec<Node *> regs;
  for (auto &step : n.steps) {
    Node *v = x;
    if (step.op == "CALL") v = out.call(body, {regs[step.lhs]});
    else if (step.op == "ADDI") {
      Node *k = out.b().constant(Ty::I64, step.rhs);
      if (fp) k = out.b().make(Op::SIToF, Ty::F64, {k});
      v = out.b().make(fp ? Op::FAdd : Op::Add, ty, {regs[step.lhs], k});
    } else if (step.op != "ARG") {
      Op op = step.op == "ADD"   ? (fp ? Op::FAdd : Op::Add)
              : step.op == "SUB" ? (fp ? Op::FSub : Op::Sub)
                                 : (fp ? Op::FMul : Op::Mul);
      v = out.b().make(op, ty, {regs[step.lhs], regs[step.rhs]});
    }
    regs.push_back(v);
  }
  out.ret(regs[n.result]);
  out.done();
  return body;
}

void Emitter::numeric(const Numeric &n, Node *kind, Ty ty) {
  bool fp = ty == Ty::F64;
  String suffix = fp ? "f64" : "i64";
  auto *body = numeric_body(n, ty, f.name);
  BB *fast = f.new_block(), *otherwise = f.new_block();
  b().branch(b().cmp(Op::Eq, kind, integer(fp ? 2 : 1)), fast, otherwise);
  here = fast;
  auto *arg = call(helper(m, "flua_rt_arg_" + suffix), {args[1]});
  auto *result = call(body, {arg});
  ret(call(helper(m, "flua_rt_result_" + suffix), {args[0], args[1], result}));
  here = otherwise;
}

}
