# Coroutines, errors and collection

A direct path must preserve the order in which Lua closes variables, invokes handlers and runs
finalizers. The [live threads test](../../tests/proofs/live_threads.lua) makes a suspended coroutine
visible to a collection.

[Coroutine analysis](../../src/scalar/coroutines.cpp) records the active caller chain, open slots,
expected results and pending close handlers for a known suspension schedule. A coroutine can suspend in a
nested call, metamethod or protected call. [Generator fusion](../../src/scalar/loops/generator.cpp) deals
with another case. A fresh wrapped numeric producer can share its loop with a consumer if every iteration
yields one nonempty tuple with a non-nil control value and never consumes a reply. Producer and consumer
recurrences then live in one loop. Arbitrary interaction still uses Lua's resumable frames.

[Collector and exception handling](../../src/scalar/effects.cpp) preserve the order of errors, handlers
and closing variables. A message handler sees the original error, including nil. Lua replaces a nil
result with `<no error object>` before it unwinds the stack. A failed compiler proof cannot be caught by
a user `pcall`. Parameter operations reuse Lua's rounding rules and account for the target pointer width.

The interned memory error skips the handler. A matching string literal or an immutable command-line
argument passed unchanged to `error(message, 0)` can select the correct path before any effects. In
`--report-json`, the `memory-error` test distinguishes `match` from `other`. The latter includes ordinary
strings and missing arguments, so the compiler still checks presence separately where needed. A
transformed message can require Lua.

[Reachability analysis](../../src/scalar/reachability.cpp) can model an explicit full collection. It
marks strong paths from the current registers, visible callers, upvalues, hidden varargs, loaded modules
and known coroutine stacks. A wrapper and its thread have independent identities. The active resume
boundary excludes arguments that have already moved to the other stack. A suspended thread retains its
active callers and their current cells. An untracked protected frame or callback invalidates the proof.

Weak-key tables with strong values need a fixed point. A reachable key can retain its value, which can
make another key reachable. Lua retains strings in weak tables. The pass clears weak values before
marking pending finalizers, converges again, clears dead keys and models the finalizers in reverse
registration order. It reads the actual method at invocation time. Ordinary shutdown can be modeled if
collection stayed stopped or relevant objects are proved strongly reachable through the final return. A
heap-size result, uncertain automatic collection, or an unknown finalizer keeps the collector available.

[Direct paths](values.md) · [Runtime guards](guards.md) · [Engineering index](../index.md)
