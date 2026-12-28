# FLua examples

Run these commands from this directory with `flua` on your path.
From a built source checkout, run `export PATH="$PWD/build:$PATH"` before entering `examples/`.
Each example can be copied out of the checkout. Keep the files of a multi-file example together.

```sh
flua run fib.lua
flua run lua55.lua
flua run arguments.lua -- 7 ' 13 ' 2.5 bad -5 0x10
```

| Example | What to try |
| --- | --- |
| [Fibonacci](fib.lua) and [square](square.lua) | Compare `flua --emit-ir fib.lua` with `flua --emit-opt-ir fib.lua`. |
| [Lua 5.5](lua55.lua) | Index named varargs and return two results. |
| [Arguments](arguments.lua) | Filter command-line arguments with `math.tointeger`. |
| [Generator](generator.lua) and [shutdown](shutdown.lua) | Inspect coroutine and closing behavior with `--explain-runtime`. |
| [Text](text.lua) and [replacement](transform.lua) | Match and transform strings. |
| [Words](word_counts.lua) and [byte offsets](word_stats.lua) | Count tokens and print capture spans. |
| [Vectors](vector.lua) | Trace operations on tables with metatables. |
| [Lapis](lapis/README.md) | Build a local HTTP server with SQLite and JSON. It has its own dependencies and checks. |

## Read a stream

```sh
printf 'Lua compiles Lua\nhello lua\n' | flua run streams/words.lua -- lua
printf 'api=3\nbad input\napi=17\ncache=5\n' | flua run streams/metrics.lua -- api
printf '7\n+13\n-5\nbad\n0\n' | flua run streams/samples.lua
printf 'a.b\naxb\n' | flua run streams/grep.lua -- .
```

[Metrics](streams/metrics.lua) accepts three rows, rejects one and totals 20 for `api`.
[Search](streams/grep.lua) treats the period as a literal byte.

## Build a multi-file program

```sh
flua --list-modules modules/main.lua
flua run --bundle modules/main.lua
flua run --bundle-loads loads/main.lua -- 30
flua run --c-module native.calc=cmodule/calc.c cmodule/main.lua
```

[Modules](modules/main.lua) imports a nested package twice. [Scripts](loads/main.lua)
loads the same worker into separate environments. The [C extension](cmodule/calc.c)
calls a Lua function and forwards all its results.
