# Sanitizers and formatting

```sh
CC=clang tools/sanitize.sh --helpers
CC=clang CXX=clang++ tools/sanitize.sh a64-linux x64-linux wasm32-wasi
shellcheck -x tools/sanitize.sh runtime/run-wasi
style='{BasedOnStyle: InheritParentConfig, FixNamespaceComments: false}'
git ls-files -z -- '*.c' '*.cpp' '*.h' ':!src/unity.cpp' ':!tests/native_helpers.c' |
  xargs -0 clang-format --style="$style" --dry-run --Werror
clang-format --style="$style" --sort-includes=false --dry-run --Werror src/unity.cpp tests/native_helpers.c
ruff check tools tests
ruff format --check tools tests
```

The compiler unity file and native helper tests include implementations in dependency order.
Keep that order when formatting them. Use `-i` in place of `--dry-run --Werror` to apply formatting.

Run the sanitizer script on Linux with a recent Clang and its sanitizer runtimes. `--helpers` builds and
runs [the target support checks](../../tests/native_helpers.c) in isolation. This pass enables leak
detection and stack-use-after-return checks. It exercises binary strings, slice bounds, signed
conversion, Unicode, dictionary growth, overlap, sorting, vector reallocation and long lines.

For compiler checks, build the requested targets with Meson first. The script also runs the helper
checks, instruments the host compiler, performs analyses and builds programs at `-O0` and `-O3` with IR
verification enabled. FTLC uses arena storage until process exit and checks the real stack floor. Only
the host compiler pass disables leak detection and ASan's fake stack. Address and undefined-behavior
checks remain enabled. The generated target executables are validated separately by running them against
Lua.

[Sanitizer script](../../tools/sanitize.sh) · [Local checks](../testing.md) · [Engineering index](../index.md)
