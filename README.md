# FLua

FLua compiles Lua 5.5.1 programs to native executables and WebAssembly with FTLC.
It reads Lua bytecode, builds FTLC IR and emits a standalone program.

From the checkout, [build the compiler](docs/build.md) and run a Lua expression.

```sh
meson setup build
meson compile -C build
./build/flua -e 'print(6 * 7)'
```

The last command prints `42`. Copy `build/flua` to use the compiler on another machine of the same platform.

[Compile a program](docs/usage.md) · [Try the examples](examples/README.md) · [Choose a target](docs/targets.md) · [Run the tests](docs/testing.md) · [Explore the compiler](docs/index.md)
