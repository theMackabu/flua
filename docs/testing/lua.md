# Run the upstream Lua suite

Start with one file, then run the suite for the desired target. The following commands assume a native
compiler in `build/` and local images for the Linux runs.

```sh
python3 tests/upstream.py closure
meson setup --reconfigure build -Dtargets=all -Dinternal=true
meson compile -C build
python3 tests/upstream.py --target wasm32-wasi
python3 tests/upstream.py --target a64-linux --all --native-all
python3 tests/upstream.py --internal --target x64-linux --native-all --opt Os
```

The WASI runner exposes only the test directory and creates its `tmp` subdirectory for `os.tmpname()`.
With a host stack of at least 4 MiB or an unlimited stack, both `flua run` and the test runner give Node
2 MiB for the call stack so unoptimized Wasm can reach Lua's own recursion checks. They leave the OS
limit unchanged. For the Windows suite, `FLUA_WINDOWS_RUNNER` can point to Wine or to a wrapper that
forwards the working directory and its contents as well as the executable. Copying only the executable
can cause module lookup or temporary-file checks to fail.

- `--all` compiles the upstream harness as an entry chunk. The suite loads additional test files at runtime.
- `--native-all` precompiles the test files and helper modules together. The upstream harness deliberately dumps and reloads many of the functions. The runner checks the resulting profile to confirm that the expected native root IDs were actually entered. Source constructed by the tests can still use the interpreter.
- `--internal` uses a separate `flua-internal` driver with assertions and Lua's own `T` test library. The runner checks output markers for the C API, allocation failure and bytecode tests. `--soft` requests the lighter internal mode.

The ordinary combined run uses upstream user-test mode. The assertion-enabled run uses portable mode and
includes the larger tests unless `--soft` was selected. Native shell invocation tests, OS-specific shared
library checks, absent locales and the deliberate exhaustion workload in `heavy.lua` are outside this
coverage. The ordinary production compiler never links the internal test library.

[Runner](../../tests/upstream.py) · [Targets](targets.md) · [Differential checks](differential.md) · [Engineering index](../index.md)
