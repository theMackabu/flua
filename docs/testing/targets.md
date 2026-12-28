# Check other targets

[Build the backends](../targets.md) first. Use `export FLUA_BUILD_DIR="$PWD/build-all"` for a separate
all-target build. Meson tests set this variable automatically.

Use local Docker images for non-native Linux targets. The images must already be present. The test
commands disable network access and never pull an image. Substitute your own local image names.

```sh
export FLUA_ARM_LINUX_IMAGE=ant-a64-tc
export FLUA_LINUX_IMAGE=ant-x64-tc
python3 tests/differential.py
python3 tests/generated.py --target=x64-linux --cases 96 --both
```

Set `FLUA_WINDOWS_RUNNER` to an executable wrapper accepting the generated PE path followed by the
program arguments. The wrapper should forward standard input and preserve UTF-8 arguments, standard
output and the exit status. A Wine run checks executable behavior under emulation. Hardware performance
and native Windows integration require separate measurements.

## Reproduce output across compiler hosts

The order in which a C++ compiler evaluates arguments can change the instruction stream when two
arguments both create IR instructions. FLua sequences those operations explicitly. The reproducibility
check compiles the same 16 inputs locally and in a relocated Linux compiler kit. Each pair targets the
same platform, so the test can compare complete executable files. It repeats that check for WASI32.

```sh
for host in a64-linux x64-linux; do
  meson setup "${FLUA_BUILD_DIR:-build}/hosts/$host" -Dcompiler_host="$host" -Dtargets=native,wasm32-wasi
  meson compile -C "${FLUA_BUILD_DIR:-build}/hosts/$host"
done
python3 tests/reproducible.py --host a64-linux --image ant-a64-tc
python3 tests/reproducible.py --host x64-linux --image ant-x64-tc
```

Run these commands from a Mac with both local images available. The test mounts the inputs, expected
output and kit read-only and builds in temporary storage. It accepts `--opt O0`, `--opt O3` or
`--opt Os`. A native Linux host can use the opposite Linux architecture for the comparison.

[Host tools](../build.md) · [Upstream Lua](lua.md) · [Distribution](../distribution.md) · [Engineering index](../index.md)
