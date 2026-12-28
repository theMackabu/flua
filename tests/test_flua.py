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
CLI = ROOT / "flua"
REF = BUILD / "lua55"
FIXTURES = ROOT / "tests/fixtures"


class CompilerTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="flua tests ")
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name)
        self.source = self.work / "case file.lua"

    def invoke(self, *argv, success=True, env=None, binary=False):
        r = subprocess.run(
            argv,
            check=False,
            cwd=self.work,
            capture_output=True,
            text=not binary,
            timeout=20,
            env={**os.environ, "FTLC_VERIFY_IR": "1", **(env or {})},
        )
        if success:
            self.assertEqual(r.returncode, 0, r.stderr)
        else:
            self.assertIn(r.returncode, (1, 2), r.stderr)
        return r

    def test_native_backend(self):
        version = self.invoke(CLI, "--version").stdout
        self.assertIn(HOST, version)
        self.assertEqual(
            self.invoke(BUILD / "flua", "--target=native", "--version").stdout, version
        )
        result = self.invoke(BUILD / "flua", "--target=native", "-e", "print(6*7)")
        self.assertEqual(result.stdout, "42\n")

    def test_fib_standalone(self):
        out = self.work / "my fib"
        self.source.write_bytes((FIXTURES / "fib.lua").read_bytes())
        self.invoke(CLI, "-O3", self.source, "-o", out, env={"PATH": ""})
        self.assertLessEqual(out.stat().st_size, 50 * 1024)
        self.assertNotIn(b"\x1bLua\x55", out.read_bytes())
        self.source.unlink()
        self.assertEqual(self.invoke(out, env={"PATH": ""}).stdout, "102334155\n")
        self.assertEqual(list(self.work.iterdir()), [out])

    def test_direct_recursion(self):
        ir = self.invoke(CLI, "--emit-ir", FIXTURES / "fib.lua").stdout
        self.assertIn("Call @lua_proto_1_i64 40", ir)
        self.assertIn("Call @flua_write_int", ir)
        for forbidden in (
            "lua_enter",
            "flua_op_",
            "flua_rt_",
            "StrAddr",
            "Switch",
            "luaC_",
        ):
            self.assertNotIn(forbidden, ir)
        body = ir.split("func lua_proto_1_i64(i64) -> i64 {")[1].split("\n}")[0]
        self.assertIn("Arg #0", body)
        self.assertIn("Slt ", body)
        self.assertIn("CondBr ", body)
        self.assertIn("Add ", body)
        self.assertEqual(body.count("Call @lua_proto_1_i64"), 2)
        self.assertNotIn("flua_rt_", body)
        self.invoke(CLI, "--emit-opt-ir", FIXTURES / "fib.lua", "-o", "after.ir")
        after = (self.work / "after.ir").read_text()
        self.assertIn("func main(i32, i64)", after)
        self.assertIn("func lua_proto_1_i64", after)
        self.assertNotEqual(ir, after)

    def test_specialize(self):
        ir = self.invoke(CLI, "--emit-ir", FIXTURES / "square.lua").stdout
        self.assertIn("func lua_proto_1_i64(i64) -> i64", ir)
        self.assertIn("func lua_proto_1_f64(f64) -> f64", ir)
        self.assertIn(" = Mul ", ir)
        self.assertIn(" = FMul ", ir)
        self.source.write_text(
            "local function add(a,b) return a+b end print(add(tonumber(arg[1]),2))"
        )
        ir = self.invoke(CLI, "--emit-ir", self.source).stdout
        self.assertIn("Call @flua_op_ADD", ir)
        self.assertIn("Call @flua_op_MMBIN", ir)

    def test_whole_program(self):
        for name in ("fib", "square", "points", "loops", "tables", "branches"):
            src = FIXTURES / (name + ".lua")
            self.assertIn(
                "runtime omitted", self.invoke(CLI, "--explain-runtime", src).stdout
            )
            self.invoke(CLI, "--emit-bytecode", src)
            self.assertEqual(
                self.invoke(CLI, "--from-bytecode", "--emit-ir", "a.luac").stdout,
                self.invoke(CLI, "--emit-ir", src).stdout,
            )
        ir = self.invoke(CLI, "--emit-ir", FIXTURES / "points.lua").stdout
        self.assertNotIn("flua_rt_", ir)
        self.assertIn("Alloca #24", ir)
        self.assertIn("Load.i64", ir)
        self.assertIn("Phi", ir)
        self.assertNotIn("flua_op_NEWTABLE", ir)
        self.assertIn(
            "runtime omitted",
            self.invoke(CLI, "--explain-runtime", ROOT / "tests/scalars.lua").stdout,
        )

    def test_native_arrays(self):
        src = FIXTURES / "arrays.lua"
        ir = self.invoke(CLI, "--no-runtime", "--emit-ir", src).stdout
        self.assertEqual(ir.count("Call @flua_array_new"), 2)
        self.assertEqual(ir.count("Call @flua_array_drop"), 2)
        self.assertIn("Store.i64", ir)
        self.assertIn("Load.i64", ir)
        self.assertEqual(
            self.invoke(CLI, "run", src).stdout,
            self.invoke(REF, src).stdout,
        )
        for src in [
            "local a={} for i=1,1000,2 do a[i]=i end print(a[2])",
            "local a={} for i=1,1000 do a[i]=#a end print(a[5])",
            "local a={} for i=1,1000 do a[i]=i; local v=a[1] end",
            "local a={} for i=1,1000 do if i~=42 then a[i]=i end end",
            "local a={1,2,3} for i=1,1000 do a[1]=a[1]+1 end print(a[1])",
            "local a={arg[#arg+1],2,3} print(#a)",
            "local a={} for i=1,500 do a[i]=i end a[2]=nil print(#a)",
        ]:
            self.source.write_text(src)
            self.invoke(CLI, "--no-runtime", self.source, success=False)
            self.assertEqual(
                self.invoke(CLI, "run", self.source).stdout,
                self.invoke(REF, self.source).stdout,
            )

    def test_numeric_inputs(self):
        self.source.write_text("""
local n=tonumber(arg[1])
local x=math.tointeger(arg[1])
print(n,math.type(n),x)
""")
        self.invoke(CLI, "--no-runtime", self.source, "-o", "read")
        cases = [
            "",
            "   ",
            "0",
            "0.0",
            "-.0",
            "-0.0",
            "3.5",
            "0X7ffffffffFFFFFFF",
            "0x8000000000000000",
            "0x1p-2",
            " +0x1.afp2  ",
            "0xfffffffffffffffff",
            "-0x10000",
            "1.0 ",
            "-1.25",
            "1e3",
            "9223372036854775807",
            "9223372036854775808",
            "-9223372036854775808",
            "-9223372036854775809",
            ".5",
            "0x",
            "42\t\n",
            "2e+",
            "0.25abc",
            "inf",
            "nan",
            "NaN(foo)",
            "##",
            "-1e400",
        ]
        for v in cases:
            with self.subTest(value=v):
                self.assertEqual(
                    self.invoke(self.work / "read", v).stdout,
                    self.invoke(REF, self.source, v).stdout,
                )
        src = FIXTURES / "argv.lua"
        self.assertIn("Proved all 6", self.invoke(CLI, "--explain-runtime", src).stdout)
        self.invoke(CLI, "--no-runtime", src, "-o", "sum")
        for argv in [
            [],
            ["2.5"],
            ["4", "3.0"],
            ["-2.0", "1.5"],
            ["-2e400", "1"],
            ["bad", "0x4"],
        ]:
            self.assertEqual(
                self.invoke(self.work / "sum", *argv).stdout,
                self.invoke(REF, src, *argv).stdout,
            )

    def test_optional_arguments(self):
        for program in [
            "local a={arg[1]} print(#a)",
            "local x=arg[1]; if x then x=1 else x='s' end print(x)",
        ]:
            self.source.write_text(program)
            self.invoke(CLI, "--no-runtime", self.source, "-o", "either")
            for args in ([], [""], ["nonempty"]):
                self.assertEqual(
                    self.invoke(self.work / "either", *args).stdout,
                    self.invoke(REF, self.source, *args).stdout,
                )

    def test_byte_patterns(self):
        subject = "".join(f"\\x{i:02x}" for i in range(256))
        classes = ["%" + code for code in "aAcCdDgGlLpPsSuUwWxXzZ"]
        classes += [
            "[\\x00-\\xff]",
            "[^a-z0-9]",
            "[]_a-z]",
            "[^%s,]",
            "[%a_0-9]",
            "[%]]",
            "%+",
            "%%",
            ".",
            "a",
            "\\x00",
        ]
        lines = [f'local text=("{subject}"):rep(2)']
        for key in classes:
            for modifier in ("", "+"):
                pattern = f"()({key}{modifier})()"
                lines.append(f'''do
                    local sum,count=0,0
                    for pos,token,last in text:gmatch("{pattern}") do
                        count=count+1
                        sum=(sum*31+pos+last+#token+token:byte())&0xffffffff
                    end
                    print(count,sum)
                end''')
        self.source.write_text("\n".join(lines))
        expected = self.invoke(REF, self.source).stdout
        for opt in ["-O0", "-Os", "-O3"]:
            self.assertEqual(
                self.invoke(CLI, "run", opt, "--no-runtime", self.source).stdout,
                expected,
            )

    def test_pattern_fallbacks(self):
        for pattern in (
            "%b()",
            "()",
            ".-",
            "%f[%w]",
            "[",
            "a*",
            "%1",
            "a*a*a*a*ab",
            ".?",
        ):
            src = 'for word in ("abc"):gmatch("' + pattern + '") do print(word) end'
            self.invoke(CLI, "check", "--no-runtime", "-e", src, success=False)
        path = ROOT / "tests/mixed/scans.lua"
        self.assertIn(
            "Lua runtime with", self.invoke(CLI, "--explain-runtime", path).stdout
        )
        self.assertEqual(
            self.invoke(CLI, "run", path).stdout,
            self.invoke(REF, path).stdout,
        )

    def test_argument_presence_and_radix(self):
        self.source.write_text(
            'local s=arg[1]; if not s then print("absent");return end; print(s:upper(), #s, tonumber(s, 16))'
        )
        report = self.invoke(CLI, "--explain-runtime", self.source).stdout
        self.assertIn("Proved all 3 input paths", report)
        self.invoke(CLI, "--no-runtime", self.source, "-o", "presence")
        for args in ([], [""], ["fF"], ["invalid"], ["7.0"], ["λ🙂"]):
            self.assertEqual(
                self.invoke(self.work / "presence", *args).stdout,
                self.invoke(REF, self.source, *args).stdout,
            )
        source = ROOT / "tests/proofs/radix.lua"
        self.invoke(CLI, "--no-runtime", source, "-o", "base")
        for input_value in (
            "",
            "-1",
            "+0",
            "  -FAfe  ",
            "10001",
            "0x1",
            "xYz",
            "z" * 90,
            "λ",
            "1 0",
            "FFFFFFFFFFFFFFFF",
            "-0000007f",
            "-",
            "1\\t",
            "2.0",
            "0b1001",
        ):
            expected = self.invoke(REF, source, input_value).stdout
            self.assertEqual(
                self.invoke(self.work / "base", input_value).stdout, expected
            )
        self.invoke(
            CLI,
            "--no-runtime",
            "-e",
            "print(tonumber(arg[1],16))",
            "-o",
            "bad",
            success=False,
        )
        error = self.invoke(CLI, "-e", "print(tonumber(arg[1],16))", success=False)
        self.assertIn("string expected", error.stderr)

    def test_numeric_immediates(self):
        self.source.write_text("""
local k=(arg[1] or ""):byte()
local n=tonumber(arg[2]) or 0
print(k==65.0,k~=0.0,n<50.0,1<=n,n==1,n>=0.0)
""")
        ir = self.invoke(CLI, "--no-runtime", "--emit-ir", self.source).stdout
        self.assertNotIn("Call @flua_compare_if", ir)
        self.invoke(CLI, "--no-runtime", self.source, "-o", "compare")
        for args in ([], ["A", "1.0"], ["B", "1.5"], ["", "9223372036854775807"]):
            self.assertEqual(
                self.invoke(self.work / "compare", *args).stdout,
                self.invoke(REF, self.source, *args).stdout,
            )

        self.source.write_text("""
local function compare(x) return x<50.0,1<=x,x==1,x>=0.0 end
local t=setmetatable({},{
    __lt=function(a,b) return math.type(b)=="float" end,
    __le=function(a,b) return math.type(a)=="float" end
})
print(compare(1.0))
print(compare(0/0))
print(compare(math.maxinteger))
print(compare(t))
""")
        ir = self.invoke(CLI, "--compat", "--emit-ir", self.source).stdout
        self.assertIn("lua_proto_1_f64_flow", ir)
        self.assertNotIn("Call @flua_compare_if", ir)
        self.assertEqual(
            self.invoke(CLI, "run", "--compat", self.source).stdout,
            self.invoke(REF, self.source).stdout,
        )

    def test_memory_error_dispatch(self):
        source = """
local function fail(x)
    local guard <close> = setmetatable({}, {__close=function(_,e) print("close",e) end})
    error(x,0)
end
local function map(e) print("handler",e); return "mapped" end
"""
        self.source.write_text(
            source
            + r"""
print(xpcall(fail,map,"not enough memory"))
print(xpcall(fail,map,"not enough memory\0"))
print(xpcall(function() error("not enough memory") end,map))
print(xpcall(fail,map,nil))
local co=coroutine.create(function()
    return xpcall(function() coroutine.yield(5); fail("not enough memory") end,map)
end)
print(coroutine.resume(co))
print(coroutine.resume(co))
"""
        )
        ref = REF
        self.assertEqual(
            self.invoke(CLI, "run", "--no-runtime", self.source).stdout,
            self.invoke(ref, self.source).stdout,
        )
        self.source.write_text(source + "print(xpcall(fail,map,arg[1]))")
        self.invoke(CLI, "--no-runtime", self.source, "-o", "dispatch")
        for args in (
            [],
            [""],
            ["not enough memory"],
            ["not enough memory "],
            ["normal"],
        ):
            self.assertEqual(
                self.invoke(self.work / "dispatch", *args).stdout,
                self.invoke(ref, self.source, *args).stdout,
            )
        self.source.write_text(
            source + "print(xpcall(fail,map,(arg[1] or ''):lower()))"
        )
        self.invoke(CLI, self.source, "-o", "computed")
        for message in ("NOT ENOUGH MEMORY", "ordinary"):
            self.assertEqual(
                self.invoke(self.work / "computed", message).stdout,
                self.invoke(ref, self.source, message).stdout,
            )

    def test_metamethod_proof_boundaries(self):
        for text in [
            "local t=setmetatable({},{__gc=function()print('finalized') end}); t=nil; print('body')",
            "local mt={}; local t=setmetatable({},mt); mt.__mode='v'",
            "local t=setmetatable({},{__mode='k'}); t[{}]=true; print(next(t)==nil)",
            "local t=setmetatable({},{__mode='v'}); t.k={}; print(t.k==nil)",
            "collectgarbage('stop');local t=setmetatable({},{__gc=function() print(1) end});collectgarbage('restart')",
            "collectgarbage('stop');local t=setmetatable({},{__gc=function() print(1) end});collectgarbage('step')",
            "collectgarbage('stop');local t=setmetatable({},{__gc=function() error('late') end})",
            "local t=setmetatable({},{__mode=arg[1]});t.x={};collectgarbage();print(t.x)",
            "local mt={__index=function()return collectgarbage('count')end};print(setmetatable({},mt).v)",
            "local t=setmetatable({},{__metatable=false});setmetatable(t,nil)",
            "local t=setmetatable({},{__tostring=function() return {} end});print(t)",
            "local t=setmetatable({},{__tostring=print});print(t)",
            "local a={};setmetatable(a,{__call=a});a()",
            "local a={}; local t=setmetatable(a,{__index=a}); print(t.missing)",
            "local a <close> = setmetatable({},{__close=function() error('no') end})",
            "local a <close> = setmetatable({},{__close=function() end});error('boom')",
        ]:
            self.source.write_text(text)
            self.invoke(CLI, "--no-runtime", self.source, success=False)
        self.assertIn(
            "local metamethod calls",
            self.invoke(
                CLI, "--explain-runtime", ROOT / "tests/proofs/metatables.lua"
            ).stdout,
        )

    def test_proven_cases(self):
        cases = [
            'print(("hello"):upper(), ("abc"):match("%a+"))',
            "local t=setmetatable({},{__gc=function()print('finalized') end})",
            "local out={} for i=1,300 do local t={i}; out[i]=t end print(out[1][1])",
            'for word in ("abbbc ac abc"):gmatch("ab+c") do print(word) end',
            "local t=setmetatable({},{__mode='k'}); t[{}]=true; collectgarbage(); print(next(t))",
            "local t=setmetatable({},{__mode='v'}); t.k={}; collectgarbage(); print(t.k)",
            "collectgarbage('stop');local t=setmetatable({},{__gc=function() print(1) end});collectgarbage()",
            "local t={}; t[1]=t; print(t[1]==t)",
            "local t={2,3}; for i=1,3 do print(t[i]) end",
            "local t={1,2}; for i=1,2 do t[i]=i+1 end print(t[2])",
            "local t=0; for i=1,3 do t=t+0.5 end print(t)",
            "local t={}; t[false]=42; t.x=t; print(t.x[false],t==t.x)",
            "local function f(a,b) return b,a end print(f('x',true))",
            "local t={}; do local n=7; t.f=function() return n end end do local n=3; print(t.f(),n) end",
            "local function wrap(x) return function() return function() return x end end end print(wrap(2)()())",
            "local f=function(x) return x*2 end local t={f}; print(t[1](12))",
        ]
        for text in cases:
            with self.subTest(source=text):
                self.source.write_text(text)
                self.assertIn(
                    "runtime omitted",
                    self.invoke(CLI, "--explain-runtime", self.source).stdout,
                )
                self.assertEqual(
                    self.invoke(CLI, "run", self.source).stdout,
                    self.invoke(REF, self.source).stdout,
                )

    def test_proof_limits(self):
        for text in [
            "while true do end",
            "local f; f=function(n) return f(n) end print(f(1))",
            "local out={} for i=1,300 do local t={{i}}; out[i]=t end print(out[1][1][1])",
            "local x=arg[tonumber(arg[1]) or 2]; if x then x=1 else x='s' end print(x)",
        ]:
            with self.subTest(source=text):
                self.source.write_text(text)
                self.assertIn(
                    "Lua runtime with",
                    self.invoke(CLI, "--explain-runtime", self.source).stdout,
                )
        report = self.invoke(CLI, "--explain-runtime", FIXTURES / "lua55.lua").stdout
        self.assertIn("runtime omitted", report)
        self.assertIn("Flattened 1 coroutine", report)
        self.assertIn("Resolved 1 collector", report)
        expected = self.invoke(REF, FIXTURES / "lua55.lua").stdout
        for mode in ["--no-runtime", "--compat", "--aot-only"]:
            self.assertEqual(
                self.invoke(CLI, "run", mode, FIXTURES / "lua55.lua").stdout, expected
            )
        self.assertIn(
            "runtime with",
            self.invoke(
                CLI, "--explain-runtime", "--compat", FIXTURES / "lua55.lua"
            ).stdout,
        )

    def test_proof_fixtures(self):
        for fixture in (ROOT / "tests/proofs").glob("*.lua"):
            with self.subTest(name=fixture.name):
                self.assertIn(
                    "runtime omitted",
                    self.invoke(CLI, "--explain-runtime", fixture).stdout,
                )
                ir = self.invoke(CLI, "--emit-ir", fixture).stdout
                self.assertNotIn("flua_rt_start", ir)
                if fixture.name == "captures.lua":
                    self.assertIn("Phi ", ir)
                    self.assertIn("CondBr ", ir)
                    self.assertIn("flua_int_mod", ir)
                if fixture.name == "bounds.lua":
                    self.assertIn("Call @lua_proto_1_i64", ir)
                if fixture.name == "inputs.lua":
                    self.assertIn("flua_argument", ir)
                    self.assertIn("Phi ", ir)
                self.invoke(CLI, "--no-runtime", fixture, "-o", "test")
                for args in ([], [""], ["a", "b", "c d"], ["-1"]):
                    self.assertEqual(
                        self.invoke(self.work / "test", *args, binary=True).stdout,
                        self.invoke(REF, fixture, *args, binary=True).stdout,
                    )

    def test_runtime_selection(self):
        cases = [
            (
                "local t={}; for i=1,1000,2 do t[i]=i end print(t[2])",
                "selected libraries",
            ),
            (
                "local x={}; local y={}; setmetatable(y,{__index=x}); print(type(os),y[1])",
                "selected libraries",
            ),
            ("local t={1,nil,3}; print(#t)", "selected libraries"),
            ('print(("hello"):upper(), ("(abc)"):match("%b()"))', "selected libraries"),
            ("local t={}; saved=t; print(saved==t)", "all libraries"),
            (
                'local keys={"os","debug","math"}; for i=1,#keys do print(type(_ENV[keys[i]])) end',
                "all libraries",
            ),
            ('print(type(_G["io"]),type(require("math")))', "all libraries"),
            ("local p=print; print=function(n) p(n+1) end; print(41)", "all libraries"),
            (
                """local function seq(n)
                if n<2 then return n end
                return seq(n-1)+seq(n-2)
            end
            local f=seq
            seq=function(n) return n+100 end
            print(f(3))""",
                "selected libraries",
            ),
        ]
        for text, reason in cases:
            with self.subTest(source=text):
                self.source.write_text(text)
                report = self.invoke(CLI, "--explain-runtime", self.source).stdout
                self.assertIn(reason, report)
                ir = self.invoke(CLI, "--emit-ir", self.source).stdout
                self.assertIn("Call @flua_rt_start", ir)
                self.assertEqual(
                    self.invoke(CLI, "run", self.source).stdout,
                    self.invoke(REF, self.source).stdout,
                )

    def test_empty(self):
        self.source.write_text("")
        self.assertIn(
            "runtime omitted", self.invoke(CLI, "--explain-runtime", self.source).stdout
        )
        self.assertEqual(self.invoke(CLI, "run", self.source).stdout, "")

    def test_direct_results(self):
        for name, expected in [
            ("points", "200\n"),
            ("loops", "102334155\n23\n"),
            ("branches", "42\nmissing\nzero is truthy\ttrue\n"),
            ("tables", "readings: 13.5\n3\t4.0\tnumber\n"),
            ("square", "100\n2.25\n"),
        ]:
            for opt in ("-O0", "-Os", "-O3"):
                with self.subTest(name=name, opt=opt):
                    self.assertEqual(
                        self.invoke(CLI, "run", opt, FIXTURES / (name + ".lua")).stdout,
                        expected,
                    )

    def test_evaluation_order(self):
        self.source.write_text("""
local function mark(t, n)
    t[1] = t[1] * 10 + n
    return n
end
local t = {0}
local i = 1
i, t[i] = 2, mark(t, 2) + mark(t, 3) + t[1]
print(i, t[1], t[2])
print(false and mark(t, 4), 0 or mark(t, 5), t[1])
local n = 100
do local n=n+1 print(n) end
print(n)
""")
        self.assertEqual(
            self.invoke(CLI, "run", self.source).stdout,
            "2\t28\tnil\nfalse\t0\t28\n101\n100\n",
        )

    def test_require_direct(self):
        out = self.work / "out"
        out.write_text("untouched")
        for text in (
            "print(collectgarbage('count'))",
            "while true do end",
            "print(tonumber(arg[1])+1)",
        ):
            self.source.write_text(text)
            failure = self.invoke(
                CLI, "--no-runtime", self.source, "-o", out, success=False
            )
            self.assertIn("--no-runtime", failure.stderr)
            self.assertEqual(out.read_text(), "untouched")
            self.invoke(
                CLI, "--no-runtime", "--emit-ir", self.source, "-o", out, success=False
            )
            self.assertEqual(out.read_text(), "untouched")
        self.invoke(CLI, "--emit-bytecode", FIXTURES / "tables.lua")
        self.assertEqual(
            self.invoke(CLI, "run", "--no-runtime", "--from-bytecode", "a.luac").stdout,
            self.invoke(REF, FIXTURES / "tables.lua").stdout,
        )
        self.assertIn(
            "Tried 2 plans",
            self.invoke(
                CLI, "--explain-runtime", ROOT / "tests/proofs/captures.lua"
            ).stdout,
        )

    def test_invalid_cli(self):
        self.source.write_text("print(1)")
        for args in [
            ("-o", self.source),
            ("-o", "."),
            ("--boom",),
            ("--check",),
            ("-O",),
            ("-O1",),
            ("-O2",),
            ("-Oz",),
            ("--target=invalid",),
            ("--target=",),
            ("run", "-o", "out"),
            (
                "run",
                "--target=a64-linux" if HOST == "x64-linux" else "--target=x64-linux",
            ),
        ]:
            with self.subTest(args=args):
                self.invoke(CLI, *args, self.source, success=False)
        self.assertEqual(self.source.read_text(), "print(1)")

    def test_target_names(self):
        for name in ("arm64-macos", "arm64-linux", "x86_64-linux", "x86_64-windows"):
            with self.subTest(target=name):
                error = self.invoke(CLI, "--target", name, "--version", success=False)
                self.assertIn(f"unsupported target {name}", error.stderr)

    def test_runtime_errors(self):
        for text, expected in [
            ("print(1//0)", "divide by zero"),
            ("local t={}; t[nil]=1", "table index is nil"),
            ("for i=1,5,0 do print(i) end", "step is zero"),
            ("local t={false}; print(t[1]+2)", "arithmetic on a boolean"),
        ]:
            with self.subTest(source=text):
                self.source.write_text(text)
                r = self.invoke(CLI, "run", self.source, success=False)
                self.assertIn(expected, r.stderr)

    def test_source_error(self):
        self.source.write_text("local x =\n)")
        out = self.work / "out"
        out.write_text("keep\n")
        r = self.invoke(CLI, self.source, "-o", out, success=False)
        self.assertIn("case file.lua:2:", r.stderr)
        self.assertEqual(out.read_text(), "keep\n")

    def test_bytecode(self):
        ref = REF
        self.source.write_bytes((FIXTURES / "fib.lua").read_bytes())
        listing = self.invoke(CLI, "--list-bytecode", self.source).stdout
        self.assertIn("CLOSURE", listing)
        self.assertIn("MMBIN", listing)
        self.invoke(CLI, "--emit-bytecode", self.source)
        binary = self.work / "a.luac"
        self.assertEqual(binary.read_bytes()[:5], b"\x1bLua\x55")
        self.source.unlink()
        self.assertEqual(self.invoke(ref, binary).stdout, "102334155\n")
        self.assertEqual(
            self.invoke(CLI, "run", "--from-bytecode", binary).stdout, "102334155\n"
        )
        self.invoke(CLI, binary, success=False)
        self.invoke(
            ref,
            "-e",
            "io.open('stripped.luac','wb'):write(string.dump(function() print(6*7) end,true)):close()",
        )
        self.assertEqual(
            self.invoke(CLI, "run", "--from-bytecode", "stripped.luac").stdout, "42\n"
        )

    def test_args(self):
        self.source.write_text("print(arg[1],arg[2],...)")
        self.assertEqual(
            self.invoke(CLI, "run", self.source, "--", "A B", "-C").stdout,
            "A B\t-C\tA B\t-C\n",
        )

    def test_runtime_loader_policy(self):
        self.source.write_text('local f,e=load("return 1"); print(f and f(),e)')
        r = self.invoke(CLI, "run", self.source)
        self.assertEqual(r.stdout, "1\tnil\n")
        self.assertIn(
            "Runtime-loaded chunks",
            self.invoke(CLI, "--explain-runtime", self.source).stdout,
        )
        r = self.invoke(CLI, "run", "--aot-only", self.source)
        self.assertIn("nil\tFLua AOT", r.stdout)
        self.assertIn(
            "disabled by --aot-only",
            self.invoke(CLI, "--explain-runtime", "--aot-only", self.source).stdout,
        )

    def test_instruction_listings(self):
        listing = self.invoke(CLI, "--list-bytecode", FIXTURES / "fib.lua").stdout
        for marker in ("lua_proto_1", "sJ=", "A=", "K[", '"print"', "-> "):
            self.assertIn(marker, listing)
        literal = self.invoke(CLI, "--list-bytecode", "-e", r'print("a\0b")').stdout
        self.assertIn(r'"a\x00b"', literal)
        dest = self.work / "listing.asm"
        if shutil.which("llvm-objdump") or shutil.which("otool"):
            self.invoke(CLI, "-S", FIXTURES / "fib.lua", "-o", dest)
            self.assertIn("lua_proto_1_i64", dest.read_text())
        if shutil.which("wasm-tools") and available("wasm32-wasi"):
            self.invoke(
                CLI,
                "--target=wasm32-wasi",
                "--emit-asm",
                FIXTURES / "fib.lua",
                "-o",
                dest,
            )
            self.assertIn("(module", dest.read_text())
            self.assertIn("i64", dest.read_text())

    def test_loop_regions(self):
        src = ROOT / "tools/mixed.lua"
        report = self.invoke(CLI, "--explain-runtime", src).stdout
        self.assertEqual(report.count("Guarded native loop"), 4)
        ir = self.invoke(CLI, "--emit-ir", src).stdout
        self.assertIn("Call @flua_rt_callee", ir)
        self.assertIn("Call @flua_rt_loop_ok", ir)
        self.assertIn("Call @flua_op_CALL", ir)
        self.assertIn("func lua_proto_6_loop_", ir)
        for mode in ["kernel", "add", "dot", "affine", "pair"]:
            self.assertEqual(
                self.invoke(CLI, "run", src, "--", mode, "1500").stdout,
                self.invoke(REF, src, mode, "1500").stdout,
            )

    def test_mixed_ir(self):
        source = ROOT / "tests/mixed/dispatch.lua"
        report = self.invoke(CLI, "--explain-runtime", source).stdout
        self.assertIn("Guarded native entries for 5 of 10 nested functions", report)
        self.invoke(CLI, "--no-runtime", source, success=False)
        ir = self.invoke(CLI, "--emit-ir", source).stdout
        self.assertIn("Call @flua_rt_start", ir)
        self.assertIn("Call @flua_rt_fresh", ir)
        self.assertIn("Call @flua_rt_input", ir)
        self.assertIn("Call @flua_op_MMBIN", ir)
        self.assertIn("Call @flua_op_GETFIELD", ir)
        self.assertIn("func lua_proto_1_i64_f64(i64, f64) -> f64", ir)
        self.assertIn("func lua_proto_2_i64_i64(i64, i64) -> i64", ir)
        self.assertIn("Call @flua_rt_put_f64", ir)
        loop = ir.split("func lua_proto_5_i64_i64(i64, i64) -> i64 {")[1].split("\n}")[
            0
        ]
        self.assertIn("Phi ", loop)
        self.assertIn("Mul ", loop)
        self.assertNotIn("flua_op_", loop)
        self.assertNotIn("flua_rt_", loop)
        self.assertIn("func lua_proto_5_f64_i64(f64, i64) -> i64", ir)
        self.assertIn("Call @flua_forlimit", ir)
        self.assertNotIn("func lua_proto_5_i64_f64", ir)
        self.source.write_text(
            "local function f(a,b) local t={a,b} return a+b end print(f(1,2),collectgarbage('count')>0)"
        )
        ir = self.invoke(CLI, "--emit-ir", self.source).stdout
        self.assertIn("Call @flua_op_NEWTABLE", ir)
        self.assertNotIn("func lua_proto_1_i64", ir)

    def test_mixed_dynamic_behavior(self):
        for src in sorted((ROOT / "tests/mixed").glob("*.lua")):
            with self.subTest(name=src.name):
                expected = self.invoke(REF, src).stdout
                for level in ("-O0", "-Os", "-O3"):
                    self.assertEqual(
                        self.invoke(CLI, "run", level, src).stdout, expected
                    )
                self.invoke(CLI, "--emit-bytecode", src)
                self.assertEqual(
                    self.invoke(CLI, "run", "--from-bytecode", "a.luac").stdout,
                    expected,
                )

    def test_upstream(self):
        for name in ("bwcoercion", "events", "tpack", "gengc", "closure", "coroutine"):
            with self.subTest(test=name):
                source = ROOT / "vendor/lua/testes" / (name + ".lua")
                expected = self.invoke(REF, source).stdout
                self.assertEqual(self.invoke(CLI, "run", source).stdout, expected)

    @unittest.skipUnless(available("x64-linux"), "no x64-linux target")
    def test_linux(self):
        self.invoke(CLI, "--target=x64-linux", FIXTURES / "fib.lua")
        header = (self.work / "a.out").read_bytes()
        self.assertEqual(header[:6], b"\x7fELF\x02\x01")
        self.assertEqual(header[18:20], b"\x3e\x00")

    def test_cross_targets(self):
        targets = self.invoke(CLI, "--list-targets").stdout
        for target, expected in [
            ("a64-linux", b"\x7fELF"),
            ("x64-windows", b"MZ"),
            ("wasm64-wasi", b"\0asm"),
        ]:
            self.assertIn(target, targets)
            if not available(target):
                continue
            with self.subTest(target=target):
                binary = self.work / "test"
                self.invoke(
                    CLI, "--target", target, FIXTURES / "argv.lua", "-o", binary
                )
                data = binary.read_bytes()
                self.assertTrue(data.startswith(expected))
                if target == "a64-linux":
                    self.assertEqual(int.from_bytes(data[18:20], "little"), 183)
                if target == "x64-windows":
                    offset = int.from_bytes(data[60:64], "little")
                    self.assertEqual(data[offset : offset + 6], b"PE\0\0\x64\x86")
                if target == "wasm64-wasi":
                    if shutil.which("wasm-tools"):
                        self.invoke("wasm-tools", "validate", binary)
                    if shutil.which("node"):
                        self.assertEqual(
                            self.invoke(
                                CLI,
                                "run",
                                "--target",
                                target,
                                FIXTURES / "argv.lua",
                                "--",
                                "2.5",
                                "3",
                            ).stdout,
                            "2.5\t3\t9\n",
                        )

    @unittest.skipUnless(available("wasm32-wasi"), "no wasm32-wasi target")
    def test_wasm(self):
        self.invoke(CLI, "--target=wasm32-wasi", FIXTURES / "fib.lua")
        module = self.work / "a.wasm"
        self.assertEqual(module.read_bytes()[:8], b"\0asm\x01\0\0\0")
        if shutil.which("wasm-tools"):
            self.invoke("wasm-tools", "validate", module)
        if shutil.which("node"):
            self.assertEqual(
                self.invoke("node", ROOT / "runtime/wasi.cjs", module).stdout,
                "102334155\n",
            )
            self.assertEqual(
                self.invoke(
                    CLI, "run", "--target=wasm32-wasi", FIXTURES / "square.lua"
                ).stdout,
                "100\n2.25\n",
            )


if __name__ == "__main__":
    unittest.main(verbosity=2)
