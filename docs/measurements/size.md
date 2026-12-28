# Fibonacci and executable size

[The Fibonacci check](../../tools/bench_fib.py) compiled the Lua and [C](../../tools/workloads/fib.c)
versions with the same FTLC backend. Each executable printed `102334155`. Across 12 alternating
launches after one warmup, FLua ran in 96.19 ms and C in 95.34 ms. The repeat measured 94.45 ms and
93.53 ms. Build times were 12.78 ms for FLua and 5.92 ms for C on the first run. This comparison
covers one recursive integer function.

## Runtime costs

[Fibonacci](../../tests/fixtures/fib.lua) can run without a Lua state. `--compat` also links the
complete Lua runtime and the loader for newly created chunks. These files were built at `-O3` without
profiling. Sizes are bytes.

| Target | `--no-runtime` | `--compat` |
|---|---:|---:|
| `a64-macos` | 49,888 | 547,568 |
| `a64-linux` | 10,816 | 489,280 |
| `x64-linux` | 9,600 | 537,408 |
| `x64-windows` | 20,992 | 602,112 |
| `wasm32-wasi` | 32,016 | 639,048 |
| `wasm64-wasi` | 31,170 | 618,197 |

The direct macOS image has 3,248 bytes of function bodies before linking, including 1,576 bytes of
Lua-derived code and entry code. Its three 16 KiB segments contain 44,224 bytes of padding.
`__LINKEDIT` adds 736 bytes. File bytes and pre-link function bytes are different measurements.
`--size-report` shows both.

## Runtime selection across programs

On the 24 examples in the measured revision, FLua 0.2 omitted Lua on 6 and FLua 0.3-dev on all 24.
That is a deliberately selected set. All 34 upstream test scripts retained Lua when analyzed
individually. The compiler found guarded entries in 18 of those files, covering 121 of 1,064 nested
functions. These are static candidates, so they say nothing about how frequently a guard succeeds. The
[testing notes](../testing.md) cover execution checks.

[Runtime policy](../reports.md) · [Method](method.md) · [Measurements](../performance.md) · [Engineering index](../index.md)
