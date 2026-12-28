import http.client
import json
import select
import shutil
import socket
import subprocess
import sys
import tempfile
from contextlib import closing, contextmanager
from http.cookies import SimpleCookie
from pathlib import Path

ADA = {"id": 42, "name": "Ada"}
LIN = {"id": 7, "name": "Lin"}


def get(conn, path, expected, status=200, cookie=""):
    original = conn.sock
    conn.request("GET", path, headers={"Cookie": cookie} if cookie else {})
    res = conn.getresponse()
    body = res.read()
    assert res.status == status and res.getheader("Content-Type").startswith(
        "application/json"
    )
    assert json.loads(body) == expected
    assert not res.will_close and conn.sock is original
    jar = SimpleCookie(res.getheader("Set-Cookie", ""))
    return "; ".join(f"{k}={m.coded_value}" for k, m in jar.items())


def check_index(conn):
    original = conn.sock
    conn.request("GET", "/", headers={"Accept": "text/html"})
    res = conn.getresponse()
    body = res.read()
    assert res.status == 200 and res.getheader("Content-Type").startswith("text/html")
    assert b"<title>Lapis on FLua</title>" in body
    for path in (b"/users/42", b"/users/7", b"/visits"):
        assert b'href="' + path + b'"' in body
    assert not res.will_close and conn.sock is original


def reply(reader, status, expected, connection):
    line = reader.readline()
    assert int(line.split()[1]) == status, line
    headers = http.client.parse_headers(reader)
    assert headers["Connection"].lower() == connection, headers
    size = int(headers["Content-Length"])
    body = reader.read(size)
    assert len(body) == size
    if expected is None:
        assert not body
    else:
        assert json.loads(body) == expected, body
    if connection == "close":
        assert reader.read(1) == b""


def verify(port):
    address = "127.0.0.1", port
    with closing(http.client.HTTPConnection(*address, timeout=3)) as conn:
        conn.connect()
        check_index(conn)
        get(conn, "/favicon.ico", {"error": "Route not found"}, status=404)
        get(conn, "/missing", {"error": "Route not found"}, status=404)
        get(conn, "/users/42", ADA)
        get(conn, "/users/7?id=42", LIN)
        get(conn, "/users/500", {"error": "No such user"}, status=404)
        cookie = get(conn, "/visits", {"visits": 1})
        assert cookie
        get(conn, "/visits", {"visits": 2}, cookie=cookie)
        get(conn, "/visits", {"visits": 1})
        check_index(conn)
        print("HTML, missing routes, SQLite and sessions reused one TCP connection")

        with socket.create_connection(address, timeout=3) as second:
            second.sendall(b"GET /users/7 HTTP/1.1\r\nHost: local")
            get(conn, "/users/42", ADA)
            second.sendall(
                b"host\r\n\r\n"
                b"GET /users/42 HTTP/1.1\r\nHost: localhost\r\n"
                b"Connection: keep-alive, CLOSE\r\n\r\n"
            )
            with second.makefile("rb") as reader:
                reply(reader, 200, LIN, "keep-alive")
                reply(reader, 200, ADA, "close")
        get(conn, "/users/7", LIN)
        print("Idle, partial and pipelined requests passed")

    cases = [(42, 200, ADA), (500, 404, {"error": "No such user"}), (7, 200, LIN)] * 250
    with socket.create_connection(address, timeout=3) as client:
        pipeline = bytearray()
        for i, (user, _, _) in enumerate(cases):
            pipeline.extend(
                f"GET /users/{user} HTTP/1.1\r\nHost: localhost\r\n".encode()
            )
            if i == len(cases) - 1:
                pipeline.extend(b"Connection: close\r\n")
            pipeline.extend(b"\r\n")
        client.sendall(pipeline)
        with client.makefile("rb") as reader:
            for i, (_, status, row) in enumerate(cases):
                reply(
                    reader,
                    status,
                    row,
                    "close" if i == len(cases) - 1 else "keep-alive",
                )
    print("750 ordered rows and 404s passed")

    with socket.create_connection(address, timeout=3) as client:
        client.sendall(
            b"GET /users/7 HTTP/1.0\r\nConnection: Keep-Alive\r\n\r\n"
            b"GET /users/42 HTTP/1.0\r\n\r\n"
        )
        with client.makefile("rb") as reader:
            reply(reader, 200, LIN, "keep-alive")
            reply(reader, 200, ADA, "close")

    with socket.create_connection(address, timeout=3) as client:
        client.sendall(b"POST /users/42 HTTP/1.1\r\nHost: localhost\r\n\r\n")
        with client.makefile("rb") as reader:
            reply(reader, 405, None, "close")

    for header, status in (
        (b"Host: second", 400),
        (b"X-Extra: a\r\n" * 63 + b"X-Extra: b", 431),
        (b"Content-Length: 1", 400),
        (b"Transfer-Encoding: chunked", 400),
        (b"X-Test: " + b"a" * 16384, 431),
    ):
        with socket.create_connection(address, timeout=3) as client:
            client.sendall(
                b"GET /users/42 HTTP/1.1\r\nHost: localhost\r\n" + header + b"\r\n\r\n"
            )
            with client.makefile("rb") as reader:
                reply(reader, status, None, "close")
    print("HTTP/1.0 and request framing passed")

    with socket.create_connection(address, timeout=8) as client:
        client.sendall(b"GET /users/42 HTTP/1.1\r\nHost: localhost\r\n\r\n")
        with client.makefile("rb") as reader:
            reply(reader, 200, ADA, "keep-alive")
            assert not select.select([client], [], [], 0.1)[0]
            assert reader.read(1) == b""
    print("Idle timeout passed")


@contextmanager
def server(binary):
    with tempfile.TemporaryDirectory() as work:
        app = Path(work) / "server"
        shutil.copy2(binary, app)
        p = subprocess.Popen(
            [str(app), "0"],
            cwd=work,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            env={"LUA_PATH": "/nonexistent", "LUA_CPATH": "/nonexistent", "PATH": ""},
        )
        try:
            assert select.select([p.stdout], [], [], 8)[0], "no ready message"
            ready = p.stdout.readline().decode().strip()
            assert ready.startswith("Listening on http://127.0.0.1:"), ready
            yield int(ready.rsplit(":", 1)[1]), p.pid
            assert p.poll() is None
        finally:
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(3)
                except subprocess.TimeoutExpired:
                    p.kill()
                    p.wait()
            log = p.stderr.read()
            if log:
                print(log.decode(errors="replace"), file=sys.stderr)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: verify.py PATH_TO_SERVER")
    with server(sys.argv[1]) as (port, _):
        verify(port)
    print("All HTTP checks passed")
