# Inspect a compiled program

Start with `--explain-runtime`. It describes the compiler's decision and the operation
that first required general Lua behavior. Compare two builds of the same function.

```sh
./build/flua --explain-runtime tests/fixtures/fib.lua
./build/flua --size-report tests/fixtures/fib.lua
./build/flua --size-report --compat tests/fixtures/fib.lua
```

| Policy | What the compiler must provide |
| --- | --- |
| Default | Compile known functions. Include Lua state and the interpreter for late loads when needed. |
| `--no-runtime` | Cover every input without a Lua state, or fail. Native buffers and C library calls remain possible. |
| `--aot-only` | Allow a Lua state but disable interpretation of new chunks. An unresolved load returns a Lua error. |
| `--compat` | Include the full runtime, libraries and loader. Compiled functions keep their guarded specializations. |

**Generated code.** Use `--list-bytecode` to see Lua instructions and `--emit-ir` or
`--emit-opt-ir` to inspect FTLC IR before or after optimization. `-S` uses
`llvm-objdump`, `otool` or `objdump` for native disassembly and `wasm-tools` for Wasm.
`--symbols` keeps names where the target supports them.

**Machine-readable results.** `--report-json` describes modules, guards and possible execution paths.
`--stats` writes build times and code sizes to standard error. `--size-report` measures the file layout
of a temporary executable, including padding and the pre-link sizes of individual functions.

## Use a profile

```sh
work=$(mktemp -d)
source_file=tools/workloads/feedback.lua
./build/flua run --profile "$source_file" -- 2000000 2 2.5 7.0 2>"$work/run.jsonl"
./build/flua --profile-report "$work/run.jsonl" "$source_file"
./build/flua --profile-use "$work/run.jsonl" "$source_file" -o "$work/trained"
"$work/trained" 1200000 -9 0.125 3.0
```

`--profile` writes a JSON event to standard error on normal exit. Direct runs report the
selected path and buffer lifetimes. Runtime runs report function entries, guarded loops,
interpreter transfers and observed numeric signatures. Both profile commands accept
repeated files from the same program. The reader checks the program key and record bounds.
Training ranks the signatures to try first. Their type and identity checks still run.

[Profile reader](../src/cli/profile.cpp) · [Specialization](compiler/guards.md) · [Timing method](performance.md) · [Engineering index](index.md)
