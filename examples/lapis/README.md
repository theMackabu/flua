# Lapis on FLua

Build a standalone, single-threaded HTTP server with Lapis, SQLite, JSON and signed sessions. Each GET goes through the Lapis router. The server listens on 127.0.0.1 only.

## Build and test

Start in this directory with Meson 1.10 or newer, Ninja, Python 3 and `flua` on your path.
To use a particular compiler, add `-Dflua=/absolute/path/to/flua` to setup.
Meson downloads eight source archives on first use and checks them against the [pinned hashes](vendor).
Later builds can reuse the local sources.

```sh
meson setup build
meson compile -C build
meson test -C build --print-errorlogs
./build/server 3000
```

Open [the index](http://127.0.0.1:3000/) for links to the example routes. Unknown paths return a JSON 404.

In another terminal, request two different rows over one connection, then a missing row. The verbose log shows connection reuse.

```sh
curl -iv http://127.0.0.1:3000/users/42 http://127.0.0.1:3000/users/7
curl -i -H 'Connection: close' http://127.0.0.1:3000/users/500
```

The database resets at startup. The `/visits` route counts visits using a signed session cookie. Stop the server with Ctrl-C.

[verify.py](verify.py) launches a standalone copy in an empty directory with Lua search paths disabled. It checks connection reuse, query and route parameter precedence, session isolation, pipelined responses including 404s across multiple reads, partial requests, idle clients, HTTP/1.0, framing errors and the idle timeout.

## Benchmark one worker

With [oha](https://github.com/hatoo/oha) on your path, run the keep-alive benchmark from the checkout. It starts and stops the server automatically. The defaults are three 12-second runs, 16 connections and one outstanding request per connection. The two client threads belong to oha. The script verifies both rows before timing and checks HTTP status counts, errors and total response bytes during each run.

```sh
python3 benchmark.py build/server
```

On Linux, use CPU affinity to keep the load generator off the server CPU. This example assumes CPUs 3 through 7 are available.

```sh
taskset -c 4-7 python3 benchmark.py build/server --server-cpu 3
```

Measure pipelining separately against a running server on port 3000. This client alternates IDs 42 and 7 on one connection, keeps up to two batches outstanding and checks every response byte in order. The defaults time 1.6 million responses after warmup. Multiple responses can share a single socket write.

```sh
python3 pipeline.py 3000 --size 32 --batches 50000
```

## Cross-compile

Run `flua --list-targets` to check which compilers are available. For ARM64 Linux, use a separate build.

```sh
meson setup build-a64 -Dtarget=a64-linux
meson compile -C build-a64
```

Use `-Dtarget=x64-linux` for x86-64 Linux. Copy the resulting `server` and [verify.py](verify.py)
to the target machine and run `python3 verify.py ./server`. Only native builds register a local test.

## How requests run

- [server.lua](server.lua) loads [app.lua](app.lua) with Lapis. [meson.build](meson.build) lists all Lua modules and C sources for a single `--aot-only` build. Lapis clones HTML rendering callbacks with `load(string.dump(fn))`. The `--bundle-loads` flag lets those clones reuse their compiled functions without enabling an interpreter.
- [loopback.lua](loopback.lua) binds the listener with LuaSocket. The native [HTTP loop](http.c) polls nonblocking sockets, reads headers and writes responses. Each complete GET gets fresh request and response objects and goes through Lapis's `app:dispatch`. This demo replaces the cqueues and lua-http transport.
- [request.lua](request.lua) defers cookie, session and buffer allocation until needed. Plain JSON responses use lua-cjson directly, so handlers must return JSON-ready data. Requests using sessions or custom headers go through Lapis rendering.
- The application prepares one parameterized SQLite statement using lsqlite3. It binds the route ID, executes the query and resets the statement on every lookup, including misses. Rows and HTTP responses are never cached.
- [hmac.c](hmac.c) implements the session HMAC calls with BearSSL. [net.c](net.c) supplies declarations for LuaSocket on FTLC. Reverse DNS is unavailable.

## Limits

Keep this local. The demo uses a fixed signing key, an in-memory database and no TLS. It accepts GET requests without bodies, with up to 256 clients, 16 KiB per request head and 64 header fields. Keep-alive defaults on for HTTP/1.1 and requires opt-in for HTTP/1.0. Explicit close wins. Idle connections expire after five seconds. A slow application handler can delay every other request.
