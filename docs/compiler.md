# Compiler source layout

Start at [main.cpp](../src/main.cpp). The [CLI](../src/cli/targets.cpp) selects the target.
The [driver](../src/cli/driver.cpp) loads the entry chunk, chooses the runtime and lowers the program to FTLC IR.

| Subsystem | Declarations and types | Implementation |
|---|---|---|
| CLI | [cli/](../include/cli) | [Options, driver, explanations and image reports](../src/cli) |
| Lua frontend | [frontend/](../include/frontend) | [Bytecode, constant evaluation, bundles and library selection](../src/frontend) |
| Native code generation | [aot/](../include/aot) | [FTLC integration, IR emission and opcode dispatch](../src/aot) |
| Guarded specialization | [flow/](../include/flow) | [Control flow, guards, loop regions and feedback](../src/flow) |
| Whole-program analysis | [scalar/](../include/scalar) | [Frame simulation, calls, tables and effects](../src/scalar), [loops](../src/scalar/loops) and [text](../src/scalar/text) |
| Scalar lowering | [lower.h](../include/scalar/lower.h) | [IR generation from a completed plan](../src/scalar/lower) |

**Unity build.** [unity.cpp](../src/unity.cpp) assembles the C++ compiler and FTLC backend.
[frontend/unity.c](../src/frontend/unity.c) compiles Lua with its host-side adapters so they can use the
private types of the pinned Lua release. FTLC compiles both units with yyjson in one invocation.
The [target runtime](../runtime) is embedded separately.

**Adding code.** Keep declarations in `include/` and definitions in `src/`.
Include each implementation once from its unity file. Reserve `.inc` for textual fragments.
The [Meson build](../meson.build) generates the FTLC prefix from the pinned fork.

[Follow a chunk](compiler/pipeline.md) · [Run the checks](testing.md) · [Engineering index](index.md)
