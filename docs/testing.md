# Run the checks

From a [configured checkout](build.md), run the native suites. Meson builds the pinned Lua 5.5.1
reference interpreter as a test dependency. The compiler and tests can run without the examples directory.

```sh
meson test -C build --print-errorlogs
meson test -C build modules reports --print-errorlogs
```

| Suite | What it checks |
| --- | --- |
| [flua](../tests/test_flua.py) | CLI behavior, generated IR, bytecode, direct proofs and runtime errors |
| [modules](../tests/test_modules.py) | Import discovery, embedded scripts and late loading |
| [cmodules](../tests/test_cmodules.py) | Static C modules, callbacks, deferred statements and diagnostics |
| [reports](../tests/test_reports.py) | Runtime decisions, profile validation, guard misses and file layout |
| [streams](../tests/test_streams.py) | Binary input, incremental reads and buffer lifetimes |
| [install](../tests/test_install.py) | Standalone execution with an empty PATH, relocation and optional targets |

**More coverage.** `-Dinternal=true` builds test drivers with Lua's assertion library and adds
the `internal` suite. `-Dextended_tests=true` enables the differential and generated suites.
A build with only foreign backends compiles a smoke program for each one.

[Compare with Lua](testing/differential.md) · [Upstream tests](testing/lua.md) · [Other targets](testing/targets.md) · [Sanitizers](testing/sanitizers.md) · [Earlier checks](testing/history.md) · [Engineering index](index.md)
