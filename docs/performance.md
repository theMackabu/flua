# Measure FLua

Run a small comparison against the Lua interpreter built by Meson. Use
`--reference /path/to/lua` for an independent Lua 5.5.1 build.

```sh
meson compile -C build lua55
python3 tools/benchmark.py --time-lua sieve particles
python3 tools/benchmark.py --list
```

[The harness](../tools/benchmark.py) checks program output before comparing times.
It times compilation separately from launching the resulting executable.
A direct path can omit the Lua state. Other programs still use Lua libraries, callbacks and collection.

## Recorded runs

The following results are historical. They used FLua 0.3-dev with FTLC `b94f24d` on an
Apple M5 Pro running macOS 27.2.1. The current FTLC pin and CLI have changed since then.

| Comparison | First run | Repeat |
|---|---:|---:|
| 36 development workloads versus FLua 0.2 | 5.66× | 5.79× |
| Same workloads versus Lua 5.5.1 | 4.61× | 4.72× |
| Same comparison excluding the two coroutine fusion examples | 3.96× | 4.06× |
| Eight upstream scripts versus Lua 5.5.1 | 0.973× | 0.969× |

Each row is the geometric mean of per-workload speed ratios, including process startup.
The repeat reversed the order of the development workloads. Those workloads exercise specific
optimizations. The eight upstream scripts cover more dynamic behavior and averaged close to parity.

[Method](measurements/method.md) · [Development workloads](measurements/workloads.md) · [Upstream Lua](measurements/lua.md) · [File sizes](measurements/size.md) · [Raw samples](timings.json) · [Engineering index](index.md)
