import json
import os
import select
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from flua_targets import BUILD, ROOT

CLI = BUILD / "flua"
LUA = BUILD / "lua55"
WORDS = ROOT / "tests/fixtures/streams/words.lua"
METRICS = ROOT / "tests/fixtures/streams/metrics.lua"


class Streams(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="flua lines ")
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name)

    def cmd(self, *argv, data=b""):
        result = subprocess.run(
            argv,
            check=False,
            cwd=self.work,
            input=data,
            capture_output=True,
            timeout=25,
            env={**os.environ, "FTLC_VERIFY_IR": "1"},
        )
        self.assertEqual(result.returncode, 0, result.stderr[:500])
        return result

    def test_lines(self):
        for mode in (
            "io.lines()",
            'io.lines(nil,"*l")',
            'io.lines(nil,"L")',
            'io.stdin:lines("*L")',
        ):
            script = self.work / "stream.lua"
            script.write_text(f"""
local n=0
for line,extra in {mode} do
    print(n,#line,line:sub(1,4),line:sub(-4),extra)
    n=n+1
end
for s in io.lines() do print("again",#s) end
print(n)
""")
            exe = self.work / "lines"
            self.cmd(CLI, "--no-runtime", "--profile", script, "-o", exe)
            for data in (
                b"",
                b"\n",
                b"\n\n",
                b"\x00\xff\r\nz\x00",
                b"\n".join(b"x" * i for i in (255, 256, 257, 511, 512, 513, 65537)),
                b"\xff" * 100000 + b"\nlast",
            ):
                with self.subTest(mode=mode, size=len(data)):
                    result = self.cmd(exe, data=data)
                    self.assertEqual(
                        result.stdout, self.cmd(LUA, script, data=data).stdout
                    )
                    buffers = json.loads(result.stderr)["buffers"]
                    self.assertEqual(buffers["live_bytes"], 0)
                    self.assertEqual(buffers["allocated"], buffers["released"])

    def test_interactive(self):
        path = self.work / "prompt"
        self.cmd(
            CLI,
            "--no-runtime",
            "-e",
            "for line in io.lines() do print(#line) end",
            "-o",
            path,
        )
        with subprocess.Popen(
            [path], stdin=subprocess.PIPE, stdout=subprocess.PIPE
        ) as app:
            try:
                app.stdin.write(b"first\n")
                app.stdin.flush()
                ready, _, _ = select.select([app.stdout], [], [], 4)
                self.assertTrue(ready, "no output while input pipe remains open")
                self.assertEqual(app.stdout.readline(), b"5\n")
                self.assertEqual(app.communicate(b"second", timeout=4)[0], b"6\n")
                self.assertEqual(app.returncode, 0)
            finally:
                if app.poll() is None:
                    app.kill()

    def test_reuse(self):
        data = b"One LUA three Lua apple\n" * 24000 + b"\nlast lua"
        info = json.loads(self.cmd(CLI, "--report-json", WORDS).stdout)
        self.assertEqual(info["paths"][0]["stdin_loops"], 1)
        reference = self.cmd(LUA, WORDS, "LuA", data=data).stdout
        for opt in ("-O0", "-Os", "-O3"):
            run = self.cmd(
                CLI,
                "run",
                opt,
                "--profile",
                "--no-runtime",
                WORDS,
                "--",
                "LuA",
                data=data,
            )
            self.assertEqual(run.stdout, reference)
            usage = json.loads(run.stderr)["buffers"]
            self.assertLess(usage["peak_bytes"], 2048)
            self.assertEqual(usage["live_bytes"], 0)
            self.assertEqual(usage["allocated"], 5)

    def test_record_captures(self):
        row = b"api=12\ncache_1=42\nx=a\n\napi=5x\napi=18446744073709551616\n"
        data = row * 15000 + b"api=3"
        reference = self.cmd(LUA, METRICS, data=data).stdout
        self.assertEqual(
            reference, b"rows\t45001\trejected\t45000\tsum\t810003\napi\t180003\n"
        )
        for opt in ("-O0", "-Os", "-O3"):
            run = self.cmd(
                CLI, "run", opt, "--no-runtime", "--profile", METRICS, data=data
            )
            self.assertEqual(run.stdout, reference)
            buffers = json.loads(run.stderr)["buffers"]
            self.assertEqual(buffers["allocated"], 5)
            self.assertEqual(buffers["live_bytes"], 0)
            self.assertLess(buffers["peak_bytes"], 2048)

    def test_bounded_parse(self):
        script = self.work / "bounded.lua"
        script.write_text("""
for line in io.lines() do
    local s=line:sub(2,-2)
    local a,b=s:byte(1)
    local last=s:byte(-1)
    local i=tonumber(s,16)
    local n=math.tointeger(s)
    print(s,#s,a,b,last,i,n,type(i))
end
""")
        prose = [
            b"",
            b"0",
            b" -001 ",
            b"\x00",
            b"2\x003",
            b"-0xFA",
            b"7.0",
            b" +2.5\t",
            b"18446744073709551615",
            b"-9223372036854775808",
            b"1e4",
            b"0x1.fp+4",
            b"\xff",
        ]
        exe = self.work / "bounded"
        self.cmd(CLI, "--no-runtime", "--profile", script, "-o", exe)
        for values in (
            prose * 220,
            [b"0" * i + b"42" for i in (126, 127, 128, 129, 8191)],
        ):
            data = b"".join(b"[" + v + b"]\n" for v in values)
            result = self.cmd(exe, data=data)
            self.assertEqual(result.stdout, self.cmd(LUA, script, data=data).stdout)
            usage = json.loads(result.stderr)["buffers"]
            self.assertEqual(usage["allocated"], usage["released"])
            self.assertEqual(usage["live_bytes"], 0)
            if values[0] == b"":
                self.assertEqual(usage["allocated"], 2)

    def test_plain_search(self):
        script = ROOT / "tests/fixtures/streams/grep.lua"
        data = b"\nLua is small\nplain. text\nprefix\x00Lua\n[other]+\n\xff\n"
        path = self.work / "grep"
        self.cmd(CLI, "--no-runtime", "--profile", script, "-o", path)
        for needle in ("Lua", "", ".", "[other]+", "missing"):
            result = self.cmd(path, needle, data=data)
            self.assertEqual(
                result.stdout, self.cmd(LUA, script, needle, data=data).stdout
            )
            self.assertEqual(json.loads(result.stderr)["buffers"]["allocated"], 2)
        src = self.work / "dynamic.lua"
        src.write_text("""
for line in io.lines() do
    local part=line:sub(2,-2)
    print(line:upper():find(part:upper(),1,true))
    print(line:find(part,-5,true))
end
""")
        result = self.cmd(CLI, "run", "--no-runtime", "--profile", src, data=data)
        self.assertEqual(result.stdout, self.cmd(LUA, src, data=data).stdout)
        self.assertEqual(json.loads(result.stderr)["buffers"]["live_bytes"], 0)

    def test_fallbacks(self):
        for code in (
            "local saved;for line in io.lines() do saved=line end print(saved)",
            "for l in io.lines('input.lua') do print(l) end",
            "for v in io.lines(nil,'n') do print(v) end",
            "local stream=io.lines();print(stream())",
            "for s in io.lines() do break end",
            "local it=('a b'):gmatch('%a+'); for i=1,200 do for w in it do print(w) end end",
        ):
            with self.subTest(code=code):
                report = json.loads(self.cmd(CLI, "--report-json", "-e", code).stdout)
                self.assertNotEqual(report["mode"], "direct")
        saved = "local v;for s in io.lines() do v=s end print(v)"
        self.assertEqual(
            self.cmd(CLI, "-e", saved, data=b"first\nsecond\n").stdout, b"second\n"
        )


if __name__ == "__main__":
    unittest.main(verbosity=2)
