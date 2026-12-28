# Distribute a compiler

Copy `build/flua` to another machine of the same OS and architecture. The binary contains
the compiler, Lua headers for C extensions, the profile reader and license notices for FLua and its dependencies.
Native builds and profile commands work with an empty `PATH`. Use `flua --licenses` to read the notices.
To install the configured compilers and license files under the Meson prefix, run `meson install -C build`.

**Cross-compilers.** Place the optional `flua-TARGET` executables beside `flua`.
Use `flua --list-targets` to check which backends are available. A kit with a WASI backend
can compile Wasm on its own. Running the result still needs Node.

```sh
work=$(mktemp -d)
python3 tools/package.py "$work/kit" --target=wasm32-wasi
"$work/kit/bin/flua" --list-targets
"$work/kit/bin/flua" -e 'print(42)'
```

**Kit contents.** The packager stages files through Meson and refuses to overwrite an existing
destination. `bin/` holds the executables. `share/flua/` holds licenses and a manifest with
the host, selected targets and FTLC revision. Use `--skip-build` for an existing build,
`--all-targets` for all six targets or `--examples` to include tracked example sources.
The latter requires a Git checkout. Downloaded dependencies and local build products stay out.

**Compiler host.** To ship a compiler that itself runs on another host, use
`--host a64-linux`, `--host x64-linux` or `--host a64-macos`. For a foreign host
the packager uses a separate build under `build/hosts/`.

[Packager](../tools/package.py) · [Relocation tests](../tests/test_install.py) · [Build options](build.md) · [Engineering index](index.md)
