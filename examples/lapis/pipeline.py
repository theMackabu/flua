import argparse
import json
import socket
import time


def read_exact(conn, size):
    buf = bytearray()
    while len(buf) < size:
        chunk = conn.recv(size - len(buf))
        if not chunk:
            raise RuntimeError("server closed the pipeline early")
        buf.extend(chunk)
    return bytes(buf)


def request(port, user_id):
    return (
        f"GET /users/{user_id} HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\n"
        "User-Agent: lapis-pipeline\r\nAccept: application/json\r\n\r\n"
    ).encode()


def reference(conn, query, row):
    conn.sendall(query)
    raw = b""
    while b"\r\n\r\n" not in raw:
        raw += read_exact(conn, 1)
        if len(raw) > 16384:
            raise RuntimeError("invalid response headers")
    status, *fields = raw.rstrip().split(b"\r\n")
    headers = dict(line.lower().split(b": ", 1) for line in fields)
    body = read_exact(conn, int(headers[b"content-length"]))
    if not status.startswith(b"HTTP/1.1 200 ") or json.loads(body) != row:
        raise RuntimeError(f"unexpected response: {status!r} {body!r}")
    return raw + body


def run(port, batches, size):
    with socket.create_connection(("127.0.0.1", port), timeout=5) as conn:
        conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        first, second = request(port, 42), request(port, 7)
        a = reference(conn, first, {"id": 42, "name": "Ada"})
        b = reference(conn, second, {"id": 7, "name": "Lin"})
        block = (first + second) * (size // 2)
        expected = (a + b) * (size // 2)

        def exchange(count):
            conn.sendall(block)
            for i in range(count):
                if i + 1 < count:
                    conn.sendall(block)
                if read_exact(conn, len(expected)) != expected:
                    raise RuntimeError("response data or order changed")

        exchange(200)
        start = time.perf_counter()
        exchange(batches)
        elapsed = time.perf_counter() - start
        total = batches * size
        print(
            f"{total:,} checked responses in {elapsed:.3f}s, "
            f"{total / elapsed:,.0f} RPS, one socket, at most {size * 2} in flight"
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(
        description=(
            "Benchmark the demo's HTTP/1.1 pipeline, checking every response in order."
        )
    )
    parser.add_argument("port", type=int, nargs="?", default=3000)
    parser.add_argument("--batches", type=int, default=50000)
    parser.add_argument("--size", type=int, default=32)
    args = parser.parse_args()
    if args.batches < 1 or args.size < 2 or args.size > 128 or args.size % 2:
        parser.error("supply a positive batch count and an even size from 2 to 128")
    run(args.port, args.batches, args.size)
