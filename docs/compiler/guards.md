# Specialize functions within a Lua state

Run `./build/flua --report-json tests/mixed/conditional.lua` to see which functions can use native values while
the rest of the program still has a Lua state.

When a whole-program proof fails, the compiler can still omit unreachable libraries or individual
registrations. [Library selection](../../src/frontend/libraries.cpp) follows inherited environment slots,
including in nested functions. A first-class reference to a library table keeps the table available for
dynamic lookup and enumeration. Access to the global environment, debug facilities, C modules and late
loading requires more conservative initialization.

[Control-flow analysis](../../src/flow/graph.cpp) propagates register types to a fixed point. A live
operand must have a compatible representation on every incoming edge. Narrow bodies can include branch
merges, tail calls, record fields, string bytes, guarded helper calls and array reads.
[Call-site evidence](../../src/flow/callsites.cpp) and
[profile observations](../../src/flow/feedback.cpp) nominate signatures. Actual argument tags and
function identities are checked on entry. Each emitted function is checked for valid SSA dominance before
optimization, including in `-O0` builds.

[Function specialization](../../src/flow/specialize.cpp) can omit a guard on a parameter that no
instruction reads. For larger signatures it can admit either numeric tag if every use already requires
conversion to a double. Two parameters cannot justify converting each other in an integer-capable
operation. A value that escapes through a return or controls a numeric loop must keep the representation
expected by the body. The [guard](../../src/flow/guards.cpp) records the original tag for profile
feedback before doing any conversion.

The entry checks in [aot.c](../../runtime/aot.c) test types, function identity, stack space, hooks and
open-cell aliases. A read-only numeric field can follow at most 16 tables in an `__index` chain. A
callback, a cyclic lookup, a changed string method or a missing element can force a retry in ordinary
compiled Lua. Borrowed pointers remain valid only across operations proved free of arbitrary calls,
yields and collections.

An array guard can reuse a backing table for the duration of the checked region if every intermediate
proxy has no array or hash storage and the backing table has no metatable. A single shadowed key
disqualifies this shortcut. Each element still needs its own type check, and the next function or loop
entry resolves the chain again.

[Guarded loops](../../src/flow/regions.cpp) buffer their outputs. Mutable numeric fields require existing
raw slots. Writes are committed only at the common exit. A miss on the final iteration, such as a zero
divisor or a hole, restarts at the ordinary compiled loop with the original state. This path reproduces
required side effects, hooks and exceptions. Functions with a complete checked entry avoid a second
speculative replay of the same loop.

A small helper inside a guarded loop can branch and return through several paths. Its results meet at one
continuation in the caller. Each path must agree on the types the caller needs. For string methods the
guard looks up the name in the helper's own constant pool and checks the current method before entering
the loop. A missing byte or a mismatched element tag takes the same failure path as a miss in the caller.

At `-O3`, a loop that mutates tables can still contain
[groups of integer reads](../../src/aot/dispatch.cpp). In a closed program without hooks or coroutine
suspension, FLua keeps intermediate arithmetic in SSA and checks the type, bounds and presence of each
array element. It commits the registers only after the entire group succeeds. On a miss, the original
instructions execute from the beginning of that group. Earlier loop iterations and their writes remain
visible.

## Comparisons and table sorting

At `-O3`, the [bytecode emitter](../../src/aot/dispatch.cpp) inlines equality and order checks
in functions of up to 16 instructions. This exposes constant register indices to FTLC.
The inlined code still handles hooks and metamethods.

The [runtime sort helpers](../../runtime/sort.c) keep Lua's quicksort and comparison order.
Each access checks that the key is present in the array part of the current table. A missing
slot, a hash key or a proxy uses the Lua API. A direct store runs Lua's GC write barrier.
Pairs of integers or pairs of floats compare directly. Lua handles mixed types.
It calls custom comparators normally and reads the stack and table again after each call.
A comparator can resize the array, trigger collection or raise an error.

[Sort regression cases](../../tests/mixed/sort_runtime.lua)

[Direct paths](values.md) · [Profile feedback](../reports.md) · [Late loading](loads.md) · [Engineering index](../index.md)
