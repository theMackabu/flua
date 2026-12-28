# Call between native and late-loaded code

[The coroutine test](../../tests/compat/yield.lua) calls in both directions, inspects a suspended frame
and triggers a collection. Compare interpreter transfers in the two profiles.

```sh
./build/flua run --profile tests/compat/yield.lua
./build/flua run --profile --bundle-loads --no-runtime tests/compat/yield.lua
```

Native prototypes have nonnegative IDs. Lua allocates late-loaded prototypes with ID `-1`. When enabled,
the upstream dispatch loop runs those chunks and returns to the native bridge on a transfer to a linked
prototype. This allows calls, tail calls and coroutine resumes in either direction.

Precompiled filenames and literal source strings are compared by exact bytes. Each successful load
creates a fresh closure tree and preserves the requested mode, source name and environment. With script
bundling enabled, a native `string.dump` can carry its prototype ID in the owned Lua string object. That
process-local metadata never changes the serialized bytes. Copies, files and new input have no such
native identity.

[Bundling](../modules.md) · [Runtime policy](../reports.md) · [Lua tests](../testing/lua.md) · [Engineering index](../index.md)
