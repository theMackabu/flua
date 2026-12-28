# Earlier validation runs

These results describe earlier builds of the pinned fork. For a new revision, run the
[local suites](../testing.md) and record the compiler versions and targets again.

After the integer sort, array read and helper inlining changes, all 125 CLI tests passed on Apple silicon
macOS. At `-O0` and `-O3`, 232 cases matched the independent Lua 5.5.1 interpreter on macOS, ARM64 Linux,
x86-64 Linux and both WASI targets. Each comparison covered 3,013 output lines per target and level. The
three affected demos and focused regression cases also matched at `-Os`. Windows coverage for these
changes was compilation only.

The macOS generated suite matched on 128 programs at all three optimization levels. Both combined
upstream modes passed on ARM64 Linux at `-O3` with 28 production checks and 31 internal checks. Native
helper sanitizer checks passed on macOS and ARM64 Linux.

## Revision 3ff590c

The following checks used Lua 5.5.1 and the local FTLC fork. Apple silicon ran the macOS programs
directly. Linux tests ran in local containers, including x86-64 emulation. The Windows tests used Wine.
WebAssembly ran with Node 26.12.1.

| Check | Observed result |
|---|---|
| CLI and compiler behavior | 124 tests passed on Apple silicon macOS, ARM64 Linux and x86-64 Linux. |
| Program output | 227 cases matched an independent Lua 5.5.1 interpreter on all six targets at `-O0` and `-O3`. Each target and level matched 2,991 output lines. |
| Generated programs | 2,300 programs matched Lua on macOS. The first 200 also matched on the other five targets. All runs covered `-O0`, `-O3` and `-Os`. |
| Lua upstream checks | 468 production checks and 522 internal checks passed across the six targets and three optimization levels. The Linux internal runs included both combined modes, with 33 native files and 965 native prototypes entered in the precompiled harness. |
| Source bootstrap | FTLC reproduced its stage-two binary using system Clang on Apple silicon macOS, ARM64 Linux and x86-64 Linux. |
| Compiler-host reproducibility | 192 of 192 images matched byte for byte. The Mac compiler was compared with both Linux kits, each producing native Linux and WASI32 outputs for 16 inputs at three optimization levels. |
| Native and late-loaded calls | [The coroutine interoperability test](../../tests/compat/yield.lua) matched the reference on all six targets with seven interpreter transfers by default and zero with `--bundle-loads --no-runtime`. |
| Sanitizers | The instrumented Linux host analyzed 199 files and performed 336 builds per backend on an earlier snapshot of these changes. The macOS host with the FTLC fix analyzed 87 focused cases and performed 261 builds. The native helper process passed with leak checks enabled. |

The separate
[FTLC regression test](https://github.com/theMackabu/ftlc/blob/b94f24d5ed207abf242dc8cefce39655d10ae0fa/tests/wasm-mulh.py)
checks signed and unsigned multiply-high results. Before the fix, the two compiler hosts emitted
different `-O0` modules for both Wasm widths. The resulting files now match at all three tested levels.

These counts cover the specified inputs. They do not establish that all Lua programs qualify for the
direct path. See [performance measurements](../performance.md) for the benchmark conditions and reproduction
commands.

[Current test commands](../testing.md) · [Timing method](../performance.md) · [Engineering index](../index.md)
