# Compile a program

From a [built checkout](build.md), create a Lua file and pass it a command-line argument.
Arguments after `--` go to the program.

```sh
work=$(mktemp -d)
printf '%s\n' 'print("Hello, " .. (arg[1] or "world"))' > "$work/hello.lua"
./build/flua check "$work/hello.lua"
./build/flua run "$work/hello.lua" -- Lua
./build/flua -O3 "$work/hello.lua" -o "$work/hello"
"$work/hello" Lua
```

Both runs print `Hello, Lua`. The executable can run without the source file or an installed Lua interpreter.
`run` compiles into a temporary directory and removes it after the program exits.
`arg[0]` is the source argument for a file and `(command line)` for `-e`.

**Input.** A filename builds by default. An expression or standard input runs by default.
Use `build` to save either one. The default filename is `a.out`, `a.exe` or `a.wasm`
according to the [target](targets.md). Use `-o -` for standard output.

```sh
./build/flua -e 'print(_VERSION)'
printf 'print(42)\n' | ./build/flua -
./build/flua build -e 'print(42)' -o "$work/answer"
```

**Optimization.** Use `-O3` for speed, `-Os` for size or `-O0` to disable optimization.
`-O3` is the default. Use `--strip` to remove debug records from serialized chunks.
That can change source locations and reflection results.

**Bytecode.** `--emit-bytecode` saves one Lua 5.5 chunk. Its default output is `a.luac`.
Only use `--from-bytecode` with trusted input. To ship multiple modules together, build an executable.

```sh
./build/flua --emit-bytecode "$work/hello.lua" -o "$work/hello.luac"
./build/flua run --from-bytecode "$work/hello.luac" -- Lua
```

[Command options](../src/cli/help.txt) · [Modules](modules.md) · [Runtime policy](reports.md) · [Engineering index](index.md)
