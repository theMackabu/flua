#include "aot/lower.h"
#include "scalar/paths.h"

namespace Flua::AOT {

static void install_modules(IR::Module &m, const Bundle &bundle) {
  auto *fn = helper(m, "flua_rt_install");
  fn->blocks.clear();
  fn->next_id = 0;
  fn->cfg_changed();
  fn->name = "lua_install";
  Emitter install(m, fn);
  int script = 0;
  for (size_t j = 1; j < bundle.units.size(); j++) {
    const auto &u = bundle.units[j];
    const auto size = u.diagnostic ? std::strlen(u.diagnostic) : u.bc.length;
    auto *chunk = install.bytes(u.diagnostic ? u.diagnostic : u.bc.chunk, size);
    auto *length = install.integer(int(size));
    auto *base = install.integer(u.diagnostic ? -1 : u.base);
    Node *status;
    if (u.kind != Bundle::Module) {
      bool literal = u.kind == Bundle::Literal;
      const auto &key = literal ? u.source : u.name;
      status = install.call(helper(m, "flua_rt_script"),
                            {install.integer(script++), install.integer(literal), install.bytes(key.data(), key.size()),
                             install.integer(int(key.size())), chunk, length, base});
    } else {
      status = install.call(helper(m, "flua_rt_register"),
                            {install.args[0], install.bytes(u.name.data(), u.name.size()), chunk, length, base});
    }
    BB *ok = fn->new_block(), *bad = fn->new_block();
    install.b().branch(install.b().cmp(Op::Eq, status, install.integer(0)), ok, bad);
    install.here = bad;
    install.ret(status);
    install.here = ok;
  }
  install.ret(install.integer(0));
  install.done();
}

void lower(IR::Module &m, const Bundle &bundle, Specializations &specs, bool synchronous, bool speed) {
  const auto &program = bundle.image;
  if (bundle.units.size() > 1) install_modules(m, bundle);
  m.global_uses_ready = false;
  Vec<IR::Function *> bodies;
  for (int j = 0; j < program.count; ++j) {
    auto *f = function(m, "lua_proto_" + std::to_string(j), {Ty::I64, Ty::I64, Ty::I32});
    bodies.push_back(f);
    Emitter out(m, f);
    specs.emit(j, out);
    out.proto(program.protos[j], specs.regions[j], synchronous, speed);
  }
  auto *dispatch = helper(m, "flua_rt_dispatch");
  dispatch->blocks.clear();
  dispatch->next_id = 0;
  dispatch->cfg_changed();
  dispatch->name = "lua_enter";
  Emitter bridge(m, dispatch);
  auto &a = bridge.args;
  auto blocks = bridge.entries(a[2], program.count);
  for (int j = 0; j < program.count; j++) {
    bridge.here = blocks[j];
    bridge.ret(bridge.call(bodies[j], {a[0], a[1], a[3]}));
  }
  bridge.done();
  m.main = function(m, "main", {Ty::I32, Ty::I64});
  Emitter entry(m, m.main);
  const auto &main = bundle.units[0].bc;
  entry.ret(entry.call(helper(m, "flua_rt_start"), {entry.bytes(main.chunk, main.length),
                                                    entry.integer(int(main.length)), entry.args[0], entry.args[1]}));
  entry.done();
}

void use_script_argv(IR::Module &m) {
  auto *program = m.main;
  program->name = "lua_program";
  m.main = function(m, "main", {Ty::I32, IR::ptr_ty});
  Emitter entry(m, m.main);
  auto ir = entry.b();
  auto *argc = ir.make(Op::Sub, Ty::I32, {entry.args[0], entry.integer(1)});
  auto *argv = ir.offset(entry.args[1], Ftl::arch_info.ptr_size);
  entry.ret(entry.call(program, {argc, argv}));
  entry.done();
}

void list(const BCProgram &program) {
  for (int n = 0; n < program.count; n++) {
    const auto &p = program.protos[n];
    std::printf("lua_proto_%d (%d params, line %d)\n", n, p.params, p.line);
    for (int pc = 0; pc < p.count; pc++) {
      const auto &i = p.ops[pc];
      std::printf("  %4d  [%d]  %-12s 0x%08x", pc, i.line, i.name, i.word);
      bc_show_operands(&p, pc);
      if (StringView(i.name) == "CLOSURE") std::printf("  ; lua_proto_%d", bc_child(&program, n, i.bx));
      std::putchar('\n');
    }
  }
}

}
