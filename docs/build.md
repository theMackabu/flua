# Build FLua

Use Apple silicon macOS or ARM64 or x86-64 Linux. Install Meson 1.10 or newer, Ninja,
Git and Python 3. Without an existing FTLC compiler, you also need a C++23 compiler.
Run these commands from the root of the checkout.

```sh
meson setup build
meson compile -C build
./build/flua --version
```

**The normal build.** The default output is `build/flua`. It includes one target backend.
Meson builds the reference Lua interpreter when you [run the tests](testing.md).
To build just that interpreter for benchmarks, use `meson compile -C build lua55`.

**Sources.** Meson checks out [theMackabu/ftlc](../vendor/ftlc.wrap) and
[Lua 5.5.1](../vendor/lua.wrap) at pinned commits. The compiler links [yyjson](../vendor/yyjson.wrap)
to read profiles. After the sources are present, use `--wrap-mode=nodownload` for offline setup.
To try another Git checkout of the fork, pass `-Dftlc_source=/path/to/ftlc`.
The source checkout supplies the backend linked into FLua.

**Seed compiler.** Meson checks `../bin/ftlc` and then `PATH`. Use
`-Dftlc_seed=/path/to/ftlc` to choose the executable that builds FLua.
With no seed, or with `-Dbootstrap=true`, Meson starts from the system C++ compiler.
FTLC then compiles itself three times. Stages two and three must match byte for byte.

**Reconfigure.** Use `meson setup --reconfigure build` to change an option.
After a pin update, run `meson subprojects update ftlc`. If the update removed the
Meson overlay, run `meson subprojects packagefiles --apply ftlc`.

**Run from the checkout.** Invoke the compiler in the chosen build directory, such as
`./build/flua` or `./build-all/flua`. For the Python tools and tests, set
`FLUA_BUILD_DIR` to the absolute path of a non-default build. Meson sets it for its tests.

[Meson configuration](../meson/config/meson.build) · [FTLC bootstrap](../meson/ftlc/meson.build) · [Targets](targets.md) · [Engineering index](index.md)
