# FLua engineering

To follow one Lua function into an executable, start with [bytecode and lowering](compiler/pipeline.md),
then follow the [whole-program analysis](compiler/values.md) or the [guarded runtime path](compiler/guards.md).
Use a [report](reports.md) to see which path your program took.

| Where to start | What it covers |
| --- | --- |
| [Build FLua](build.md) | Host tools, the pinned FTLC fork, bootstrapping and offline builds |
| [Compile a program](usage.md) | Files, standard input, program arguments and optimization levels |
| [Modules and scripts](modules.md) | Bundled imports, late loading, C extensions and Lua headers |
| [Targets](targets.md) | Native hosts, cross-compilers, Docker, Windows and WASI |
| [Distribution](distribution.md) | Single executables, optional backends and relocatable kits |
| [Reports and profiles](reports.md) | IR, code size, runtime policy and feedback |
| [Source layout](compiler.md) | Compiler and runtime entry points |
| [Tables and loops](compiler/loops.md) | Array bounds, column storage, iteration and metatables |
| [Closures and effects](compiler/effects.md) | Coroutines, exceptions, collection and finalizers |
| [Strings and streams](compiler/text.md) | Borrowed bytes, Lua patterns and standard input |
| [Code loaded at runtime](compiler/loads.md) | Native callbacks, the interpreter and dumped functions |
| [Checks](testing.md) | Local tests, differential testing, upstream Lua and sanitizers |
| [Measurements](performance.md) | Workloads, timing method and recorded results |
