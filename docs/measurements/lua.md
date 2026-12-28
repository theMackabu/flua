# Upstream Lua workloads

The same FLua 0.3-dev build and Lua 5.5.1 interpreter ran these tests on an Apple M5 Pro.
All eight scripts needed a Lua state.

[A separate runner](../../tools/benchmark_upstream.py) compiled eight unmodified files from Lua's test
suite. Each script ran in a temporary directory with its helper modules. The runner alternated the
executables, discarded two warmups and measured 13 launches per program. A second run used 31
launches. Each execution had to pass the script's assertions, exit successfully and reach its final
`OK`. These tests can print random seeds and internal timings, so the runner checks completion
markers. The table shows the first run in milliseconds.

| Test | FLua | Lua | Speed ratio |
|---|---:|---:|---:|
| bitwise | 2.90 | 3.11 | 1.07× |
| closure | 3.08 | 3.53 | 1.15× |
| coroutine | 42.29 | 43.64 | 1.03× |
| events | 2.78 | 3.12 | 1.12× |
| pm | 6.68 | 6.38 | 0.96× |
| sort | 54.84 | 38.38 | 0.70× |
| math | 24.27 | 17.37 | 0.72× |
| strings | 2.74 | 3.24 | 1.18× |

All eight retained Lua. Sorting and math were the largest losses on both runs. In a separate profiled
launch of `coroutine.lua`, only one of 1,001,425 compiled function entries used a checked
specialization. The program entered the interpreter zero times. This illustrates why compiling every
linked function can still leave substantial dynamic runtime costs.

[Method](method.md) · [Development workloads](workloads.md) · [Measurements](../performance.md) · [Engineering index](../index.md)
