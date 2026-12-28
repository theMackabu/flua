# Choose a target

`--target=native` selects the platform on which the compiler runs. Meson builds that
backend by default. Add backends to a separate build to keep the native build small.

```sh
meson setup build-all -Dtargets=all
meson compile -C build-all
./build-all/flua --list-targets
./build-all/flua run --target=wasm32-wasi -e 'print(42)'
```

| Target | How to run the result |
| --- | --- |
| `a64-macos` | Apple silicon macOS |
| `a64-linux`, `x64-linux` | Matching Linux host or a local Docker image |
| `x64-windows` | Write an executable with `-o app.exe` and run it on Windows |
| `wasm32-wasi`, `wasm64-wasi` | Node with WASI Preview 1 and the requested memory model |

**Select a subset.** Use `-Dtargets=native,wasm32-wasi` for two backends.
Each configured compiler is a separate executable. If the native backend is absent,
the first requested target becomes the default. The remaining files are named `flua-TARGET`.
Use `meson compile -C build-all flua` to rebuild only the primary compiler.

**WASI.** The compiler can emit Wasm without Node. For `run`, it starts Node with an
[embedded adapter](../runtime/wasi.cjs). Only variables passed through `--env NAME=VALUE`
are exposed to the guest. Use `--dir DIR` to expose one directory as `.`.

**Linux.** Pass `run --target=x64-linux --docker-image IMAGE` with a locally available
image of the target architecture. FLua mounts the executable read-only, disables networking
and provides a temporary `/tmp`. Use `-o` to keep the file and run it yourself instead.

[Target catalog](../tools/targets.txt) · [Package a compiler](distribution.md) · [Cross-target checks](testing/targets.md) · [Engineering index](index.md)
