# Compare output with Lua

Build `lua55` with Meson or point `FLUA_REFERENCE` at an independently built Lua 5.5.1 interpreter.
Set `FLUA_BUILD_DIR` to the absolute build path if you use a directory other than `build/`.

```sh
meson compile -C build lua55
python3 tests/differential.py
python3 tests/generated.py --cases 200 --both --opts O0 O3 Os --jobs 3
python3 tests/generated.py --family thread_collections --family numeric_guards --cases 100
python3 tools/coverage.py
```

The differential runner compares output bytes for each program with the selected interpreter at `-O0` and
`-O3`. It uses the native host and installed WASI targets when Node is available. `FLUA_TEST_TARGETS` can
select a comma-separated subset. For example,
`FLUA_TEST_TARGETS=wasm32-wasi python3 tests/differential.py` runs one backend.

The generated runner cycles through 50 families. A fixed seed per case makes failures reproducible in the
same revision. `--both` also forces runtime execution of programs expected to admit a direct proof. Use
`--show 118` to see a source and `--start 118 --cases 1` to rerun it. Set `--target` to exercise a
different backend. Repeat `--family` to isolate related transformations. The coverage tool performs
analysis only. Use `--profile` to check which candidates a particular execution entered.

| Check | Failure it can expose |
|---|---|
| [Native proofs](../../tests/proofs) | An expected direct path starts depending on Lua, or its results differ at a boundary. |
| [Mixed programs](../../tests/mixed) | A guard misses a late type change, allows an inherited store, or repeats an observable effect on recovery. |
| [Stream tests](../../tests/test_streams.py) | Reads wait for EOF, a borrowed capture survives a line replacement, or allocations grow with the row count on fixed-memory workloads. |
| [Report tests](../../tests/test_reports.py) | A performance test silently runs a slower path, a profile is accepted for the wrong program, or executable accounting differs from the actual file. |
| [Generated programs](../../tests/generated.py) | Combinations of aliasing, suspension, weak roots, numeric tags and pattern choices diverge from the reference. |

The compiler verifies each emitted function and checks that its definitions dominate their uses before
optimization. Set `FTLC_VERIFY_IR=1` to enable additional FTLC verification. The command-line and
differential tests already do this for generated programs.

[Local checks](../testing.md) · [Other targets](targets.md) · [Engineering index](../index.md)
