# From a Lua chunk to machine code

**Decode Lua.** [bytecode.c](../../src/frontend/bytecode.c) asks PUC Lua 5.5.1 to parse a source chunk or
read a trusted binary chunk. It walks the prototype tree in preorder and decodes instructions using Lua's
own accessors. Offsets to child prototypes survive bundling. The host Lua state owns constants, source
names and upvalue descriptors until compilation finishes.

**Resolve modules.** [bundle.cpp](../../src/frontend/bundle.cpp) assigns a range of prototype IDs to each
source unit. [Source discovery](../../src/frontend/discovery.cpp) follows literal arguments, local
aliases and stable upvalues into direct calls and protected imports. It finds those dependencies without
executing a loader. Each explicitly mapped filename gets its own entry.
[runtime.cpp](../../src/aot/runtime.cpp) prepares separate C translation units for statically linked
modules.

**Choose execution paths.** [paths.cpp](../../src/scalar/paths.cpp) attempts a whole-program proof. Each
successful path has an ordered list of operations, values, effects and resources to release.
[specialize.cpp](../../src/flow/specialize.cpp) and [regions.cpp](../../src/flow/regions.cpp) analyze the
individual functions and loops that will run with Lua.

**Emit native code.** [lower.cpp](../../src/aot/lower.cpp) emits FTLC basic blocks, phi nodes, calls and
branches. [runtime.py](../../tools/runtime.py) prepares a fixed set of runtime helpers from the pinned
upstream sources during the compiler build. FTLC lowers the required helpers and linked C modules into
the same IR module as the program. It optimizes the module and writes the final executable or WASI
module.

The compiler's private Lua state, pointers and analysis objects never become target addresses. Native
values use FTLC integer, double, boolean and pointer types. A program with a Lua state also has a
serialized prototype tree for constants, debug metadata and resumption. Code reached through ordinary Lua
calls enters compiled blocks by prototype ID and saved program counter. Lua handles stack growth, errors,
garbage collection and coroutine state.

An opcode that supports debugging still reads Lua's volatile hook mask. The ARM64 backend emits that read
directly into a register. With hooks active, a shared helper handles tracing before the opcode reads its
frame. This ordering matters because a hook can grow the Lua stack. Vararg functions defer the first
trace until Lua has put their arguments in place. [The hook fixture](../../tests/mixed/hooks.lua)
compares the event order and returned values with Lua.

[Source layout](../compiler.md) · [Direct values](values.md) · [Guarded functions](guards.md) · [Engineering index](../index.md)
