# Strings, patterns and streams

The [stream checks](../../tests/test_streams.py) feed the program binary strings and lines that cross
buffer boundaries. They compare both output bytes and native allocation counts.

[Text analysis](../../src/scalar/text/strings.cpp) distinguishes literals, borrowed arguments, owned
buffers and borrowed matches. It propagates a length-only requirement backwards where possible. The
lifetime pass schedules drops outside the last loop or branch that needs a value.
[Output planning](../../src/scalar/text/write.cpp) can send single-use concatenations and validated
format conversions directly to the output stream. File handles or observed I/O errors still require Lua.

[Byte scanning](../../src/scalar/text/scan.cpp) builds character sets using the pinned Lua
implementation. The [matcher](../../src/scalar/lower/matcher.cpp) emits branches and loops for nonempty
sequences of up to 32 atoms, 16 captures and three positions requiring backtracking. It handles greedy
and minimal repetition, position captures, nested captures and an end anchor.
[Search](../../src/scalar/text/search.cpp) and [substitution](../../src/scalar/text/substitute.cpp)
support the start anchor where Lua recognizes it. A plain `find` can accept a dynamic needle, including
binary strings. A match failure supplies one nil to an open result list. A success refines correlated
positions and captures on the taken branch.

Captured spans keep their original storage alive. This includes captures of temporary text and subranges
of earlier captures. A literal `gsub` replacement can combine bytes, `%%`, `%0`, captures and positions.
Measurement precedes filling so a length or count can avoid the output allocation. Patterns requiring
general empty-match handling, balanced pairs, frontiers or backreferences use the ordinary Lua matcher.
Replacement tables and callbacks also retain Lua.

[Standard input](../../runtime/lines.c) uses one reusable buffer for `io.lines()` and supported
`io.stdin:lines()` forms. Empty lines, embedded zero bytes and the final unterminated line are distinct
from EOF. A slice can live only until the next read unless its bytes are copied. Explicit-base conversion
scans the bounded bytes and wraps modulo 2^64. `math.tointeger` can also accept exact floating-point
input. Its conversion uses a terminated copy and rejects embedded zeros. UTF-8 iteration uses a separate
strict code-point path.

Compiler-side [constant evaluation](../../src/frontend/constants.c) uses an allowlist of native Lua
routines and bounded storage. It never calls user callbacks. Limits also cover recursion, loop expansion,
constructed strings, speculative input paths and aggregate work. Hitting a limit selects a more general
path.

## Patterns with a Lua state

For a repetition followed by a simple suffix ending in `$`, the [runtime matcher](../../runtime/pattern.c)
computes the maximum number of bytes the suffix can consume. For instance, in `^a-.?b$`
the suffix consumes at most two bytes. The matcher must still check the repeated bytes,
but it can skip retries until at most two bytes remain. Greedy matching stops backtracking
at the same boundary.

Captures, bracket sets in the suffix, backreferences, frontiers, balanced matches and
unbounded suffixes use the ordinary retry order. The matcher also keeps that order when
the remaining recursion budget is too small to rule out a pattern complexity error.

The [runtime generator](../../tools/runtime.py) retains Lua's length and overflow checks
for `string.rep`. It fills a single repeated byte directly. For longer units, it copies
a complete unit and separator, then doubles the filled prefix up to the exact output length.

[Pattern and repetition tests](../../tests/mixed/string_runtime.lua)

[Tables](loops.md) · [Stream measurements](../testing/streams.md) · [Engineering index](../index.md)
