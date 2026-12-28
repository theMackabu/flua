# Measure build and launch time

The [recorded timings](../timings.json) contain the individual samples in milliseconds, workload
arguments, executable sizes and compiler versions. In the development section, `first` and `repeat`
preserve the launches and builds from each pass. The upstream section records the two sets of launch
times. Warmups are excluded throughout.

- The measured compiler was FLua 0.3-dev with FTLC `b94f24d`. The earlier build was FLua 0.2 with FTLC
  `6a31d6f`, saved before development. Both compiled the same source at `-O3`. The independent
  interpreter was Lua 5.5.1 built with LLVM Clang 23.1.3 at `-O3` from the pinned `onelua.c`.
- [The harness](../../tools/benchmark.py) measured wall time from spawning the process to its exit.
  Each launch column is the median of 13 timed runs after 2 warmups. Builds are medians of 5 separate
  compiler invocations after one warmup with FTLC caching disabled. Filesystem pages could remain hot.
  Each launch had to exit successfully and produce the interpreter's exact output.
- Runs are interleaved. Startup, dynamic libraries, reading source in the interpreter and writing
  output are included. Compilation of a native executable is counted separately. Short runs can be
  dominated by process startup.
- The path comes from a separate, profiled run on the measured input. A direct run can be one branch
  of a conditional executable. A runtime run may still execute optimized native loops or specialized
  functions.

## Run on Apple silicon

Use a fresh directory for the comparison interpreter and results. Adjust the Clang binary for your
system. The operating system and CPU affect timings, and running under Wine or through a
cross-architecture container changes the comparison.

```sh
results=$(mktemp -d)
clang-23 -O3 -isysroot "$(xcrun --show-sdk-path)" vendor/lua/onelua.c -o "$results/lua"
python3 tools/benchmark.py --reference "$results/lua" --time-lua --feedback --rounds 13 --build-rounds 5 --json "$results/times.json"
python3 tools/benchmark_upstream.py --reference "$results/lua" --rounds 13 --json "$results/upstream.json"
python3 tools/coverage.py
./build/flua --size-report tests/fixtures/fib.lua
./build/flua --size-report --compat tests/fixtures/fib.lua
python3 tools/bench_fib.py
```

To test the profile on changed input, reuse `$results` from the commands above.

```sh
./build/flua run --profile tools/workloads/feedback.lua -- 2000000 2 2.5 7.0 2>"$results/training.jsonl"
./build/flua --profile-use "$results/training.jsonl" tools/workloads/feedback.lua -o "$results/trained"
"$results/trained" 1200000 -9 0.125 3.0
"$results/lua" tools/workloads/feedback.lua 1200000 -9 0.125 3.0
```

For a before-and-after run, give `--compare /path/to/older/flua` to the benchmark and coverage
scripts. Point it at a saved compiler executable. The recorded timings include workload arguments,
executable sizes and checked output. The earlier compiler binary is separate from those records.

[Profile feedback](../reports.md) · [Raw timings](../timings.json) · [Measurements](../performance.md) · [Engineering index](../index.md)
