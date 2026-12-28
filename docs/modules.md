# Bundle Lua and C modules

`--bundle` follows literal `require` calls from the entry file, including simple aliases and
captured names. It registers compiled modules in `package.preload`. Lua still caches the result
in `package.loaded`. Use `--list-modules` to inspect the resolved names, files and prototype ranges.

```sh
work=$(mktemp -d)
printf '%s\n' 'return function(x) return x * 2 end' > "$work/twice.lua"
printf '%s\n' 'local twice = require "twice"' 'print(twice(21))' > "$work/main.lua"
./build/flua --list-modules "$work/main.lua"
./build/flua run --bundle "$work/main.lua"
```

**Search paths.** `-I DIR` adds a module root and enables bundling.
A dotted name such as `lib.calc` resolves to `lib/calc.lua` or `lib/calc/init.lua`.
An optional import such as `pcall(require, "plugin")` is included when available.
Use `--module NAME=FILE` when the program chooses a name at runtime.

**Scripts.** `--bundle-loads` captures literal `load` source and resolvable relative
`loadfile` and `dofile` paths. `--embed-file NAME=FILE` adds an explicit filename.
Each load gets fresh upvalues. With either option, a function reloaded directly from
its own `string.dump` can reuse native code. A copy of those bytes loses the native identity.
See [late loading](compiler/loads.md) for the fallback.

**C extensions.** `--c-module native.calc=calc.c` registers `luaopen_native_calc`.
FLua supplies the Lua headers. Add C files with `--c-source`, include directories with
`--c-include` and macros with `-DNAME=VALUE`. The pinned FTLC fork supports
`-fdefer-ts` for C deferred statements. FTLC compiles the extension sources together
with the program, so you need the sources at build time.

[Module discovery](../src/frontend/discovery.cpp) · [C API tests](../tests/test_cmodules.py) · [Runtime policy](reports.md) · [Engineering index](index.md)
