# Tables, arrays and loops

Try `./build/flua --explain-runtime tools/workloads/particles.lua`. The compiler can store values by field when
it can follow the identity of every row.

[Loop analysis](../../src/scalar/loops/analysis.cpp) keeps integer induction variables and loop-carried
values in SSA. It merges the initial and final values when a loop can run zero times. Numeric fields are
tracked by object and field name, so two aliases share the same updates. A temporary from a previous
iteration cannot become the initial value of an unrelated loop.

A [local helper](../../src/scalar/loops/calls.cpp) can be inlined into a runtime-sized loop when its
effects stay local. If each iteration replaces a record with a fresh one of the same shape, the compiler
can carry its numeric fields through the loop and preserve any alias to the original. An operation that
could distinguish the identities after a zero-trip loop, such as equality or mutation, needs the general
path.

[Array analysis](../../src/scalar/loops/arrays.cpp) recognizes a complete dense fill.
[Subscript analysis](../../src/scalar/loops/subscripts.cpp) checks both endpoints for direct, shifted and
reversed indices. A bound from a different allocation is insufficient. A subtraction from an input can
require an additional lower-bound guard to prevent wraparound on the zero-trip path. A numeric slot takes
eight bytes, and a boolean slot takes one. Fixed buffers share an 8 KiB stack budget. Larger or
input-sized buffers are freed after their last enclosing loop or branch.

[Column storage](../../src/scalar/loops/columns.cpp) gives each numeric or boolean field of a fresh
record its own buffer. Aliases to one row observe the same updates. Reusing one row for several elements,
allowing a row to escape, changing a field type or inspecting a row's identity can require Lua. A
[growable sequence](../../src/scalar/loops/append.cpp) accepts `table.insert(t, v)` or `t[#t + 1] = v`
for a single proven element type. The latter needs the current length from the same iteration with no
intervening append. A possibly empty outer loop owns the builder. The vector grows with `realloc` because
an element pointer cannot survive growth. Its exit transfers storage and the actual count to the normal
array representation. Profiles count the old and new payloads as successive buffers, excluding any
transient copies inside the allocator.

[Bulk operations](../../src/scalar/table_library.cpp) use the same bounds and ownership facts.
`table.move` uses overlap-safe copies between compatible ranges. A full copy into an empty table can
establish a second dense buffer. `table.sort` on a native buffer requires signed integers and either the
default comparison or an equivalent strict ascending or descending comparison. The
[native sorter](../../runtime/arrays.c) skips ordered input and uses insertion and merge sort for small
buffers. From 2,048 entries it uses stable byte-wise radix passes. Unsigned distances from the first
value in sort order handle both signed extremes and limit the number of passes to the width of the range.
Each algorithm uses at most one temporary array. Comparators with effects and uncertain ordering stay
with Lua.

[Native dictionaries](../../src/scalar/text/dictionary.cpp) start from empty local tables without
metatables. They accept string keys and integer values. [The storage](../../runtime/dictionary.c) copies
key bytes once per distinct key, including embedded zeros. Every read takes a snapshot that distinguishes
zero from a missing entry and survives a later update or resize. A `pairs` or `next` reduction can use
this representation only if its result is independent of traversal order. Printing keys, mixing
accumulators or relying on hash order keeps Lua's tables.

[Iterator analysis](../../src/scalar/iterate.cpp) preserves Lua 5.5's fourth closing value. For ordinary
abstract tables a `pairs` or `next` traversal must have a known array order and at most one remaining
hash key. [Metamethod analysis](../../src/scalar/metatables.cpp) follows current table and method
identities, bounded `__call` chains, comparisons and right-to-left concatenation. Library tables and
`arg` retain their Lua table type during `__eq`. A comparison against a small immediate can use the other
operand's numeric type, but a call to `__lt` or `__le` must receive the literal's original type. A
redirected `__newindex` store that can escape a loop prevents the direct proof.

[Values](values.md) · [Effects](effects.md) · [Array tests](../../tests/proofs/bulk_arrays.lua) · [Engineering index](../index.md)
