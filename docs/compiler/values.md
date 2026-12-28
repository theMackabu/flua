# Prove a direct execution path

Run `./build/flua --report-json tests/fixtures/argv.lua` to see how a single program can have several entry paths.

[The scalar plan](../../include/scalar/plan.h) follows Lua registers and models tables by identity. It
can represent a number without knowing its magnitude. This distinction matters for branch conditions,
typed calls and numeric loops. Zero and the empty string remain truthy.
[Arithmetic](../../src/aot/arithmetic.cpp) handles wrapping integers, signed floor division, Lua shifts
and mixed integer/float comparisons. [The native number helpers](../../runtime/numbers.c) preserve the
precision of integers outside the exact range of a double.

[Upvalue slots](../../src/scalar/captures.cpp) reference live registers until a scope closes. Closing
detaches each cell once for every closure that shares it. [Reflection](../../src/scalar/reflection.cpp)
uses the same cell and prototype IDs for upvalue reads, writes and joins. A known call chain retains
function names, source positions, tail-call information, named locals and hidden varargs.
`debug.getlocal` and `debug.setlocal` on an ordinary suspended frame use its current cells, including
changes made by another closure. Unknown frames, unsupported temporary slots, registry access and hooks
require Lua.

[Input decisions](../../src/scalar/inputs.cpp) can split a program by argument presence, numeric
conversion, integer conversion or a comparison with Lua's memory error message. A loop index within
`1..#arg` gives a non-null string, even for an empty argument. Ranges, decimal run lengths and UTF-8
validity can add entry guards. Every guard that selects a whole program version runs before its first
observable effect. If only some combinations are proved, the executable includes a general native entry
for the rest. A `--no-runtime` build must cover every combination.

A decreasing integer parameter bounds [recursive specialization](../../src/flow/recursion.cpp). The
compiler checks the base path and the progress of recursive arguments. The general proof caps the initial
rank at 128. A narrower unary proof permits 512. Larger or unknown recursion uses ordinary Lua frames
when the guard cannot succeed.

For a direct build, `--report-json` lists the separate paths. Its counts are static operation or
allocation sites. `--profile` reports the actual path taken and payload bytes allocated and released by
native buffers. It excludes stack slots, allocator metadata, file buffers and any real Lua heap.

[Lowering](pipeline.md) · [Tables and loops](loops.md) · [Reports](../reports.md) · [Engineering index](../index.md)
