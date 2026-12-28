import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from flua_targets import BUILD, ROOT, available

HOST = (BUILD / "host").read_text().strip()
CLI = BUILD / "flua"
REF = BUILD / "lua55"


class ModuleTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="flua modules ")
        self.addCleanup(tmp.cleanup)
        self.cwd = Path(tmp.name)
        self.app = self.cwd / "app"
        self.app.mkdir()

    def cmd(self, *args, okay=True, data=None):
        r = subprocess.run(
            args,
            cwd=self.cwd,
            env={
                **os.environ,
                "FTLC_VERIFY_IR": "1",
                "LUA_PATH": "./?.lua;./?/init.lua",
            },
            input=data,
            capture_output=True,
            timeout=35,
            check=False,
        )
        if okay:
            self.assertEqual(r.returncode, 0, r.stderr)
        else:
            self.assertIn(r.returncode, (1, 2), r)
        return r

    def put(self, name, src):
        out = self.app / name
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(src)
        return out

    def test_embedded_scripts(self):
        main = self.put(
            "main.lua",
            """
local function load_one(offset)
    local chunk = assert(loadfile("worker.lua","t",{offset=offset}))
    return chunk()
end
local a,b=load_one(20),load_one(35)
print(a~=b,a(22),b(7),debug.getinfo(a,"S").source)
print(package.preload["worker.lua"]==nil)
local bad,why=loadfile("worker.lua","b")
print(bad,why)
local f=assert(load("return function(n) return 2*n end","=named"))()
print(f(3),debug.getinfo(f,"S").source)
local co=coroutine.create(function() return dofile("yield.lua") end)
print(coroutine.resume(co))
print(coroutine.resume(co,37))
print(dofile("nested/one.lua"))
""",
        )
        self.put("worker.lua", "return function(x) return offset+x end")
        self.put("yield.lua", 'local n=coroutine.yield("ready");return n+5,"done"')
        self.put("nested/one.lua", 'return dofile("nested/two.lua")+2')
        self.put("nested/two.lua", "return 40")
        expected = subprocess.check_output([REF, main.name], cwd=self.app, timeout=10)
        result = json.loads(
            self.cmd(CLI, "--report-json", "--aot-only", "--bundle-loads", main).stdout
        )
        self.assertFalse(result["interpreter"])
        kinds = [u["kind"] for u in result["modules"]]
        self.assertEqual(kinds.count("file"), 4)
        self.assertEqual(kinds.count("literal"), 1)
        self.assertNotIn(
            b"return function(n)",
            self.cmd(CLI, "--bundle-loads", "--list-modules", main).stdout,
        )
        programs = []
        for opt in ("-O0", "-O3", "-Os"):
            dest = self.cwd / ("app-" + opt)
            self.cmd(
                CLI, opt, "--bundle-loads", "--aot-only", "--profile", main, "-o", dest
            )
            programs.append(dest)
        shutil.rmtree(self.app)
        for dest in programs:
            data = self.cmd(dest)
            self.assertEqual(expected, data.stdout)
            self.assertEqual(json.loads(data.stderr)["interpreter_transfers"], 0)

    def test_direct_scripts(self):
        main = self.put(
            "main.lua",
            """
local loader=assert(loadfile("defs.lua","t",{offset=14}))
local f=loader(5)
print(f(23), debug.getinfo(f,"S").source, dofile("ready.lua"))
local a=assert(load("return function(x) return x+offset end","=fresh","t",{offset=21}))()
print(a(21),debug.getinfo(a,"S").short_src)
local k=21
local function add(x) return x+k end
local data=string.dump(add,true)
print(#data,assert(load(data,"=again","b",22))(20))
print(load(data, "wrong", "t"))
""",
        )
        self.put("defs.lua", "local n=...; return function(x) return x+n+offset end")
        self.put("ready.lua", 'return "ready", 7')
        expected = subprocess.check_output([REF, main.name], cwd=self.app)
        report = json.loads(
            self.cmd(CLI, "--report-json", "--bundle-loads", main).stdout
        )
        self.assertEqual(report["mode"], "direct")
        self.assertEqual(report["paths"][0]["script_loads"], 4)
        exe = self.cwd / "static scripts"
        self.cmd(CLI, "--bundle-loads", "--no-runtime", main, "-o", exe)
        shutil.rmtree(self.app)
        self.assertEqual(self.cmd(exe).stdout, expected)

    def test_dump_native_identity(self):
        src = ROOT / "tests/compat/dump.lua"
        expected = self.cmd(REF, src)
        regular = self.cmd(CLI, "run", "--profile", src)
        fused = self.cmd(CLI, "run", "--profile", "--bundle-loads", src)
        self.assertEqual(fused.stdout, expected.stdout)
        self.assertEqual(regular.stdout, expected.stdout)
        self.assertGreater(json.loads(regular.stderr)["interpreter_transfers"], 80)
        self.assertEqual(json.loads(fused.stderr)["interpreter_transfers"], 1)
        script = src.read_text().split("local original=")[0]
        result = self.cmd(
            CLI, "--profile", "--bundle-loads", "--aot-only", "-e", script
        )
        self.assertEqual(json.loads(result.stderr)["interpreter_transfers"], 0)

    def test_dump_wire_format(self):
        code = "local x=9;local function build(a) return function(b) return x+a+b end end; io.write(string.dump(build,true))"
        expected = self.cmd(REF, "-e", code).stdout
        self.assertTrue(expected.startswith(b"\x1bLua"))
        for flags in [("--compat",), ("--no-runtime",)]:
            result = self.cmd(CLI, "--bundle-loads", *flags, "-e", code)
            self.assertEqual(result.stdout, expected)

    def test_explicit_file(self):
        src = self.put("real file.lua", "return 1,...")
        main = self.put(
            "entry.lua",
            'local f=assert(loadfile(arg[1]));print(f(42));print(debug.getinfo(f,"S").source)',
        )
        path = self.cwd / "main"
        mapping = "script name.lua=" + str(src)
        self.cmd(CLI, "--embed-file", mapping, "--aot-only", main, "-o", path)
        self.assertEqual(
            self.cmd(path, "script name.lua").stdout, b"1\t42\n@script name.lua\n"
        )
        self.cmd(
            CLI,
            "--embed-file",
            mapping,
            "--embed-file=" + mapping,
            main,
            "-o",
            path,
            okay=False,
        )
        self.cmd(CLI, "--embed-file", mapping, main, "-o", src, okay=False)
        self.cmd(CLI, "--embed-file", "bad", main, "-o", path, okay=False)
        self.assertEqual(src.read_text(), "return 1,...")
        self.cmd(CLI, "--embed-file=" + mapping, "--strip", main, "-o", path)
        src.unlink()
        self.assertEqual(self.cmd(path, "script name.lua").stdout, b"1\t42\n=?\n")

    def test_loaded_code_selection(self):
        f = ROOT / "tests/compat/embedded.lua"
        regular = self.cmd(CLI, "run", "--profile", f)
        native = self.cmd(CLI, "run", "--bundle-loads", "--profile", f)
        self.assertEqual(native.stdout, self.cmd(REF, f).stdout)
        self.assertEqual(native.stdout, regular.stdout)
        self.assertEqual(json.loads(native.stderr)["interpreter_transfers"], 1)
        self.assertGreater(json.loads(regular.stderr)["interpreter_transfers"], 20)
        shadow = self.put(
            "shadow.lua",
            """
local f=io.write
local function via(local_env)
    local _ENV=local_env
    return load("not Lua")
end
print(via({load=function(x)return x end}))
""",
        )
        data = json.loads(
            self.cmd(CLI, "--report-json", "--bundle-loads", shadow).stdout
        )
        self.assertEqual(len(data["modules"]), 1)

    def test_recursive_bundle(self):
        shutil.copytree(ROOT / "tests/fixtures/modules", self.app, dirs_exist_ok=True)
        main = self.app / "main.lua"
        listing = self.cmd(CLI, "--list-modules", main).stdout.splitlines()
        self.assertEqual(
            [row.split(b"\t")[0] for row in listing],
            [b"<main>", b"lib.geometry", b"lib.ops"],
        )
        self.cmd(CLI, "check", "--no-runtime", "--bundle", main)
        bins = []
        for flags in [["--no-runtime"], ["--compat"], ["--compat", "--strip"]]:
            path = self.cwd / str(len(bins))
            self.cmd(CLI, "--bundle", *flags, main, "-o", path)
            bins.append(path)
        shutil.rmtree(self.app)
        for path in bins:
            self.assertEqual(
                self.cmd(path).stdout, b"lib.geometry\t:preload:\n25\ttrue\n"
            )

    def test_deferred_syntax_errors(self):
        main = self.put(
            "main.lua",
            """
print(load("return !", "=example"))
print(load("return !", "@a/very/long/chunk/name/with/an/extension/for/testing/truncation.lua"))
print(load("return !"))
print(loadfile("bad.lua"))
print(pcall(dofile,"bad.lua"))
print(loadfile("bad.lua","b"))
print(dofile("valid.lua"))
""",
        )
        self.put("bad.lua", "#!/usr/bin/lua\nlocal t = {\n!}\n")
        self.put("valid.lua", "return 42")
        expected = subprocess.check_output([REF, main.name], cwd=self.app)
        report = json.loads(
            self.cmd(CLI, "--report-json", "--bundle-loads", main).stdout
        )
        self.assertEqual(report["mode"], "direct")
        self.assertEqual(sum(u["syntax_error"] for u in report["modules"]), 2)
        builds = []
        for mode in ("--no-runtime", "--compat", "--aot-only"):
            exe = self.cwd / ("snapshot" + mode)
            self.cmd(CLI, mode, "--bundle-loads", main, "-o", exe)
            builds.append(exe)
        self.put(
            "main.lua", 'print(load("return !",arg[1]));print(loadfile("bad.lua"))'
        )
        dest = self.cwd / "named"
        self.cmd(CLI, "--bundle-loads", "--aot-only", main, "-o", dest)
        dynamic = subprocess.check_output([REF, main.name, "=named"], cwd=self.app)
        shutil.rmtree(self.app)
        for exe in builds:
            self.assertEqual(self.cmd(exe).stdout, expected)
        self.assertEqual(self.cmd(dest, "=named").stdout, dynamic)

    def test_loader_aliases_and_protected_calls(self):
        main = self.put(
            "main.lua",
            """
local req, protect, run, compile = require, pcall, dofile, load
local name, source = "deep.module", "return ... * 2"
local function resolve()
    return function() return req(name) end
end
local ok,a=protect(req,"optional")
local b,c=xpcall(req, tostring, "also")
local missing=pcall(req,"not_installed")
local loaded,f=protect(compile,source,"=doubler")
print(ok,a,b,c,missing,resolve()(),loaded,f(21))
local name="step.lua"
print(protect(run,name))
""",
        )
        self.put("optional.lua", 'local r=require; return r("helper")+1')
        self.put("helper.lua", "return 7")
        self.put("also.lua", "return 9")
        self.put("deep/module/init.lua", "return 23")
        self.put("step.lua", 'return require("helper")+2')
        flags = ("--bundle", "--bundle-loads", "--aot-only")
        data = json.loads(self.cmd(CLI, "--report-json", *flags, main).stdout)
        names = {u["name"] for u in data["modules"]}
        self.assertEqual(
            names,
            {None, "deep.module", "optional", "also", "helper", "step.lua", "load#1"},
        )
        self.assertFalse(data["interpreter"])
        builds = []
        for opt in ("-O0", "-O3"):
            exe = self.cwd / ("linked-" + opt)
            self.cmd(CLI, *flags, opt, "--profile", main, "-o", exe)
            builds.append(exe)
        shutil.rmtree(self.app)
        for exe in builds:
            result = self.cmd(exe)
            self.assertEqual(
                result.stdout, b"true\t8\ttrue\t9\tfalse\t23\ttrue\t42\ntrue\t9\n"
            )
            self.assertEqual(json.loads(result.stderr)["interpreter_transfers"], 0)

    def test_loader_reassignment(self):
        main = self.put(
            "main.lua",
            """
local r=require
local function replace()
    return function() r=function(x) return x end end
end
local function nested() return r("not-a-module") end
replace()()
local other=require
if arg[1] then other=function(x) return #x end end
local _ENV={print=print, require=function(x) return x end}
print(nested(),other("not-a-module"),require("shadow"))
""",
        )
        self.assertEqual(
            len(self.cmd(CLI, "--list-modules", main).stdout.splitlines()), 1
        )
        self.assertEqual(
            self.cmd(CLI, "run", "--bundle", main, "--", "use local").stdout,
            b"not-a-module\t12\tshadow\n",
        )

    def test_native_cached_loader(self):
        main = self.put(
            "main.lua",
            """
local a,from=require "state"
local b,again=require "state"
print(a==b,from,again)
print(a.inc(),b.inc())
package.loaded.state=nil
print(require("state").inc())
local f,e=load("return 9")
print(f==nil)
""",
        )
        self.put(
            "state.lua",
            """
local name,kind=...
assert(name=="state" and kind==":preload:")
local x=0
return {inc=function() x=x+1; return x end}
""",
        )
        self.put("unused.lua", 'error("loader must be lazy")')
        self.cmd(
            CLI,
            "--bundle",
            "--aot-only",
            "--module",
            "unused=app/unused.lua",
            main,
            "-o",
            "cached",
        )
        shutil.rmtree(self.app)
        self.assertEqual(
            self.cmd(self.cwd / "cached").stdout,
            b"true\t:preload:\tnil\n1\t2\n1\ntrue\n",
        )

    def test_closed_module_graph(self):
        self.put(
            "count.lua",
            """
local M={}
function M.words(text)
    local t={}
    for k in text:gmatch("%w+") do t[k]=(t[k] or 0)+1 end
    return t
end
return M
""",
        )
        flags = ("--bundle", "--bundle-loads")
        images = []
        for n, expr in enumerate(
            (
                'require("count")',
                'dofile("count.lua")',
                'assert(loadfile("count.lua","t"))()',
                'assert(load("return require(\'count\')","=import"))()',
            )
        ):
            main = self.put("main.lua", f"local t={expr}.words(arg[1]); print(t.a,t.b)")
            report = json.loads(self.cmd(CLI, "--report-json", *flags, main).stdout)
            self.assertEqual(report["mode"], "selected", expr)
            self.assertFalse(report["interpreter"], expr)
            exe = self.cwd / f"words{n}"
            self.cmd(CLI, *flags, main, "-o", exe)
            images.append(exe)
        shutil.rmtree(self.app)
        for exe in images:
            self.assertEqual(self.cmd(exe, "a a b").stdout, b"2\t1\n")

    def test_open_module_graph(self):
        main = self.put("main.lua", 'local run=require("worker");print(run(arg[1]))')
        for expr in (
            "assert(load(s))()",
            'assert(_G["load"](s))()',
            'assert(load("return "..s:sub(8)))()',
            "assert((function(f) return f(s) end)(load))()",
            'assert(load("return load"))()(s)()',
        ):
            with self.subTest(expr=expr):
                self.put("worker.lua", "return function(s) return " + expr + " end")
                flags = ("--bundle", "--bundle-loads")
                plan = json.loads(self.cmd(CLI, "--report-json", *flags, main).stdout)
                self.assertTrue(plan["interpreter"])
                run = self.cmd(CLI, "run", *flags, "--profile", main, "--", "return 42")
                self.assertEqual(run.stdout, b"42\n")
                self.assertGreater(json.loads(run.stderr)["interpreter_transfers"], 0)

    def test_explicit_and_search_roots(self):
        main = self.put("main.lua", "local mod=require(arg[1]); print(mod(21))")
        self.put("name with spaces.lua", "return function(x) return x*2 end")
        self.assertEqual(
            self.cmd(
                CLI,
                "run",
                "--module=tools.twice=app/name with spaces.lua",
                main,
                "--",
                "tools.twice",
            ).stdout,
            b"42\n",
        )
        self.put("main.lua", 'print(require "answer")')
        (self.cwd / "lib").mkdir()
        (self.cwd / "lib" / "answer.lua").write_text("return 123")
        self.put("answer.lua", "return 1")
        self.assertEqual(
            self.cmd(CLI, "run", "-Ilib", main).stdout, b"123\t:preload:\n"
        )

    def test_false_and_nil_module_results(self):
        main = self.put(
            "main.lua",
            'print(require "empty"); print(require "empty"); print(require "again"); print(require "again")',
        )
        self.put("empty.lua", 'print("first")')
        self.put("again.lua", 'print("load");return false')
        expected = b"first\ntrue\t:preload:\ntrue\nload\nfalse\t:preload:\nload\nfalse\t:preload:\n"
        for flags in (["--no-runtime"], ["--compat"]):
            self.assertEqual(
                self.cmd(CLI, "run", "--bundle", *flags, main).stdout, expected
            )

    def test_cyclic_graph(self):
        main = self.put("main.lua", 'print(require("a").value)')
        self.put(
            "a.lua", 'local m={}; package.loaded.a=m; m.value=require("b"); return m'
        )
        self.put("b.lua", 'local a=require("a");return type(a)')
        self.assertEqual(self.cmd(CLI, "run", "--bundle", main).stdout, b"table\n")
        self.cmd(CLI, "check", "--bundle", "--no-runtime", main, okay=False)

    def test_module_diagnostics(self):
        main = self.put("main.lua", 'require("missing")')
        path = self.cwd / "old"
        path.write_text("keep")
        self.assertIn(
            b"'missing' not found",
            self.cmd(CLI, "--bundle", main, "-o", path, okay=False).stderr,
        )
        other = self.put("missing.lua", "local x =")
        self.assertIn(
            b"missing.lua", self.cmd(CLI, "check", "--bundle", main, okay=False).stderr
        )
        self.assertEqual(path.read_text(), "keep")
        other.write_text("return 2")
        for args in (
            ["--bundle", "-o", other],
            ["--bundle", "--emit-ir", "-o", other],
            ["--module", "bad", "-o", path],
            ["--module=string=app/missing.lua", "-o", path],
            ["--module=a=app/missing.lua", "--module=a=app/missing.lua", "-o", path],
            ["--bundle", "--emit-bytecode", "-o", path],
        ):
            with self.subTest(args=args):
                self.cmd(CLI, *args, main, okay=False)
                self.assertEqual(path.read_text(), "keep")
                self.assertEqual(other.read_text(), "return 2")

    def test_source_forms(self):
        self.assertEqual(
            self.cmd(CLI, "-e", "print(...)", "--", "one", "two").stdout, b"one\ttwo\n"
        )
        self.assertEqual(self.cmd(CLI, "-", data=b"print(40+2)\n").stdout, b"42\n")
        self.assertEqual(
            self.cmd(CLI, "check", "-e", "error('not executed')").stdout, b""
        )
        self.cmd(CLI, "check", "-e", "local !", okay=False)
        self.cmd(CLI, "-e", "return 9", "--compat", "--no-runtime", okay=False)
        for args in (
            ["--no-runtime", "--compat"],
            ["--compat", "--aot-only"],
            ["--aot-only", "--compat"],
            ["--from-bytecode"],
            ["--list-bytecode", "--emit-ir"],
        ):
            self.cmd(CLI, *args, "-e", "print(42)", okay=False)
        compiled = self.cmd(
            CLI, "--strip", "--emit-bytecode", "-e", "print(42)", "-o", "-"
        ).stdout
        self.assertEqual(compiled[:5], b"\x1bLua\x55")
        self.assertEqual(
            self.cmd(CLI, "run", "--from-bytecode", "-", data=compiled).stdout, b"42\n"
        )

    def test_compat(self):
        for f in (ROOT / "tests/compat").glob("*.lua"):
            with self.subTest(script=f.name):
                ref = self.cmd(REF, f).stdout
                for opt in ("-O0", "-O3", "-Os"):
                    self.assertEqual(self.cmd(CLI, "run", opt, f).stdout, ref)
        path = self.put("shadow.lua", "return 7")
        main = self.put(
            "main.lua",
            """local f=assert(load("return require('shadow') + ...")); print(f(4))""",
        )
        self.cmd(CLI, "--module", f"shadow={path}", main, "-o", "mixed")
        shutil.rmtree(self.app)
        self.assertEqual(self.cmd(self.cwd / "mixed").stdout, b"11\n")

    def test_tracebacks(self):
        src = self.put(
            "main.lua",
            "local function boom() error('boom') end\nlocal function middle() boom() end\nmiddle()",
        )
        error = self.cmd(CLI, "run", src, okay=False).stderr
        self.assertIn(b"main.lua:1: boom", error)
        self.assertIn(b"stack traceback:", error)
        self.assertIn(b"main.lua:2:", error)
        self.assertIn(b"main.lua:3:", error)
        error = self.cmd(
            CLI,
            "run",
            "-e",
            'local f=assert(load("error(42)","=late"));f()',
            okay=False,
        ).stderr
        self.assertIn(b"late:1:", error)
        self.assertIn(b"(command line):1:", error)
        error = self.cmd(
            CLI,
            "run",
            "-e",
            "error(setmetatable({},{__tostring=function() return 'my message' end}))",
            okay=False,
        ).stderr
        self.assertEqual(error, b"my message\n")

    def test_variadic(self):
        src = self.put(
            "varargs.lua",
            """
local function forward(a,...) return select('#',...),a,select(-2,...) end
local function hidden(...t) return t[1], t.n, t[10],... end
local function named(a,...items)
    items[1]=items[1]+1
    return #items,items.n,items[1],...
end
local function defaults(x,y) return x,y end
print(forward(4,5,6,7))
print(hidden(1,nil,4))
print(named(4,5,6))
print(defaults(1),defaults(1,2,3))
local function gather(...) local t={...}; return #t,t[2] end
print(gather(4,5,6))
""",
        )
        self.assertEqual(
            self.cmd(CLI, "run", "--no-runtime", src).stdout, self.cmd(REF, src).stdout
        )

    def test_resolution_uses_environment_identity(self):
        src = self.put(
            "main.lua",
            """local t={require=function(x) return #x end}
local function test() return t.require("not-a-module") end
print(test())
""",
        )
        listing = self.cmd(CLI, "--list-modules", src).stdout.splitlines()
        self.assertEqual(len(listing), 1)
        self.assertEqual(self.cmd(CLI, "run", "--bundle", src).stdout, b"12\n")
        self.put("child.lua", "return 21")
        self.put(
            "main.lua",
            """local v=2
local function nested() local k=v; return function() return k*require("child") end end
print(nested()())
""",
        )
        self.cmd(CLI, "--strip", "--emit-bytecode", src, "-o", self.app / "main.luac")
        self.assertEqual(
            self.cmd(
                CLI, "run", "--from-bytecode", "--bundle", self.app / "main.luac"
            ).stdout,
            b"42\n",
        )
        self.put(
            "main.lua",
            """local n=0; local function inc() n=n+1; return n end
print(inc(),inc(),coroutine.running()~=nil and ("ok"):match("%a+")=="ok")""",
        )
        self.assertEqual(
            self.cmd(CLI, "run", "--no-runtime", src).stdout, b"1\t2\ttrue\n"
        )
        self.put(
            "main.lua",
            """local n=0; local function inc() n=n+1; return n end
print(inc(),inc(),coroutine.running()~=nil and ("(ok)"):match("%b()")=="(ok)")""",
        )
        report = self.cmd(CLI, "--explain-runtime", src).stdout
        self.assertIn(b"selected libraries: base, string, coroutine", report)
        self.assertIn(b"loader omitted", report)
        self.assertEqual(self.cmd(CLI, "run", src).stdout, b"1\t2\ttrue\n")
        self.put(
            "main.lua",
            """local function get() return function() return _ENV end end
print(assert(get()()['load']("return 42"))())""",
        )
        self.assertEqual(self.cmd(CLI, "run", src).stdout, b"42\n")

    def test_runner_arguments(self):
        main = self.put("check name λ.lua", "print(arg[0],#arg,...)")
        runners = [(HOST, [])]
        if shutil.which("node") and available("wasm32-wasi"):
            runners.append(("wasm32-wasi", []))
        for target, key in (
            ("a64-linux", "FLUA_ARM_LINUX_IMAGE"),
            ("x64-linux", "FLUA_LINUX_IMAGE"),
        ):
            if os.environ.get(key):
                runners.append((target, ["--docker-image", os.environ[key]]))
        for target, flags in runners:
            with self.subTest(target=target, options=flags):
                run = (CLI, "run", "--target=" + target, *flags)
                self.assertEqual(
                    self.cmd(*run, "--no-runtime", main, "--", "-n", "", "λ").stdout,
                    os.fsencode(main) + "\t3\t-n\t\tλ\n".encode(),
                )
                self.assertEqual(
                    self.cmd(*run, "--compat", "-e", "print(arg[0], #arg, ...)").stdout,
                    b"(command line)\t0\n",
                )

    def test_wasi_files(self):
        wasi = shutil.which("node") and available("wasm32-wasi")
        if not wasi:
            self.skipTest("WASI tests require Node and a wasm32-wasi compiler")
        src = self.put(
            "read.lua",
            """local f=loadfile("late.lua")
print(os.getenv("FLUA_TEST"), f and f(), arg[1])""",
        )
        self.put("late.lua", "return 42")
        args = (CLI, "run", "--target=wasm32-wasi")
        self.assertEqual(
            self.cmd(*args, src, "--", "--env").stdout, b"nil\tnil\t--env\n"
        )
        self.assertEqual(
            self.cmd(
                *args, "--dir", "app", "--env", "FLUA_TEST=a=b", src, "--", "--dir"
            ).stdout,
            b"a=b\t42\t--dir\n",
        )
        self.cmd(CLI, "run", "--dir", self.app, src, okay=False)
        self.cmd(*args, "--env", "missing", src, okay=False)

    def test_deferred_file(self):
        main = self.put(
            "main.lua",
            'local f = assert(loadfile("app/late.lua","t",{n=5})); print(f(3),dofile("app/more.lua"))',
        )
        self.cmd(CLI, main, "-o", "late")
        self.put("late.lua", "return n+...")
        self.put("more.lua", "return 11")
        self.assertEqual(self.cmd(self.cwd / "late").stdout, b"8\t11\n")


if __name__ == "__main__":
    unittest.main(verbosity=2)
