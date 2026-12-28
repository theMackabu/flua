# Check streaming memory use

The following input has two distinct keys and includes two malformed records per block.

```sh
python3 -c 'import sys; sys.stdout.buffer.write(b"api=23\ncache=17\napi=0\nrejected\ncache=2\napi=8\nbad=3x\napi=1\n" * 125000)' |
    ./build/flua run --profile --no-runtime tests/fixtures/streams/metrics.lua -- api
```

In the recorded Apple silicon run, the program accepted 750,000 rows, rejected 250,000 and returned a
total of 6,375,000 with an `api` subtotal of 4,000,000. Lua 5.5.1 produced identical output. Both one
block and 125,000 blocks required five tracked allocations. Peak payload size was 968 bytes and no
tracked bytes remained at exit. The counters exclude stack, code, allocator metadata and C library
buffers. Longer lines or more distinct keys can raise the peak.

[String storage](../compiler/text.md) · [Local checks](../testing.md) · [Engineering index](../index.md)
