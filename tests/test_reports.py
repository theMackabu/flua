import json
import os
import re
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


class Reports(unittest.TestCase):
    def setUp(self):
        d = tempfile.TemporaryDirectory(prefix="flua report ")
        self.addCleanup(d.cleanup)
        self.work = Path(d.name)

    def cli(self, *args):
        return subprocess.run(
            [CLI, *args],
            cwd=self.work,
            capture_output=True,
            text=True,
            check=True,
            env={**os.environ, "FTLC_VERIFY_IR": "1"},
            timeout=40,
        )

    def test_static_report(self):
        src = self.work / 'quote " λ.lua'
        src.write_text('error("this is not evaluated")')
        data = json.loads(self.cli("--report-json", src).stdout)
        self.assertEqual(data["modules"][0]["source"], str(src))
        self.assertEqual(data["mode"], "selected")
        self.assertFalse(data["interpreter"])
        direct = json.loads(
            self.cli("--report-json", ROOT / "tests/fixtures/argv.lua").stdout
        )
        self.assertEqual(len(direct["paths"]), 6)
        self.assertEqual(direct["mode"], "direct")
        self.assertEqual(
            {path["inputs"][0]["type"] for path in direct["paths"]},
            {"integer", "float", "nil"},
        )
        body = json.loads(
            self.cli(
                "--report-json", "--bundle", ROOT / "tests/fixtures/modules/main.lua"
            ).stdout
        )
        self.assertEqual(
            [m["name"] for m in body["modules"]], [None, "lib.geometry", "lib.ops"]
        )
        dynamic = json.loads(self.cli("--report-json", ROOT / "tools/mixed.lua").stdout)
        self.assertEqual(dynamic["guarded_loops"], 4)
        self.assertEqual(dynamic["functions"][6]["loops"][0]["callee_guards"], 1)

    def test_profiling(self):
        source = 'local function f(x,y) return x+y end;print(f(1,2),f("1",9));print(load("return 42")())'
        expected = "3\t10\n42\n"
        ordinary = self.cli("-e", source)
        self.assertEqual(ordinary.stdout, expected)
        self.assertEqual(ordinary.stderr, "")
        profile = self.cli("--profile", "-e", source)
        self.assertEqual(profile.stdout, expected)
        data = json.loads(profile.stderr)
        self.assertEqual(data["event"], "flua-profile")
        self.assertEqual(data["functions"][1]["entries"], 2)
        self.assertEqual(data["functions"][1]["fast_entries"], 1)
        self.assertEqual(data["interpreter_transfers"], 1)
        result = self.cli(
            "run", "--profile", ROOT / "tools/mixed.lua", "--", "dot", "1000"
        )
        stats = json.loads(result.stderr)
        self.assertEqual(stats["interpreter_transfers"], 0)
        self.assertEqual(stats["functions"][-1]["loop_attempts"], 3)
        self.assertEqual(stats["functions"][-1]["fast_loops"], 3)

    def test_conditional_paths(self):
        src = ROOT / "tests/mixed/conditional.lua"
        report = json.loads(self.cli("--report-json", src).stdout)
        self.assertTrue(report["conditional"])
        self.assertTrue(report["interpreter"])
        self.assertTrue(
            any("maximum" in x for path in report["paths"] for x in path["inputs"])
        )
        body = self.cli("--emit-ir", src).stdout
        self.assertIn("Call @lua_general", body)
        self.assertIn("Call @flua_parse_input", body)
        failure = subprocess.run(
            [CLI, "check", "--no-runtime", src], capture_output=True, check=False
        )
        self.assertNotEqual(failure.returncode, 0)
        for args, mode, loads in [
            ([], "runtime", 1),
            (["bad"], "runtime", 1),
            (["1", "2"], "direct", 0),
            (["1.75", "-4"], "direct", 0),
            (["2"], "direct", 0),
            (["1", "9223372036854775807"], "runtime", 0),
        ]:
            with self.subTest(args=args):
                result = self.cli("run", "--profile", src, "--", *args)
                self.assertEqual(
                    result.stdout, self.cli("run", "--compat", src, "--", *args).stdout
                )
                self.assertEqual(result.stdout.count("once"), 1)
                profile = json.loads(result.stderr)
                self.assertEqual(profile["mode"], mode)
                self.assertEqual(profile["interpreter_transfers"], loads)
        for args, mode in [(["23"], "direct"), (["1.0"], "runtime"), (["x"], "direct")]:
            result = self.cli(
                "run", "--profile", ROOT / "tools/workloads/bytes.lua", "--", *args
            )
            data = json.loads(result.stderr)
            self.assertEqual(data["mode"], mode)
            if mode == "direct":
                self.assertEqual(data["buffers"]["live_bytes"], 0)

    def test_collector_proofs(self):
        src = ROOT / "tests/proofs/collector.lua"
        report = json.loads(self.cli("--report-json", src).stdout)
        self.assertEqual(report["mode"], "direct")
        self.assertEqual(report["paths"][0]["weak_tables"], 4)
        self.assertEqual(report["paths"][0]["finalizer_registrations"], 5)
        program = 'print(collectgarbage("param","stepsize"))'
        for target in [HOST, "wasm32-wasi", "wasm64-wasi"]:
            if target != HOST and not shutil.which("node"):
                continue
            if not available(target):
                continue
            self.assertEqual(
                self.cli("--target=" + target, "--no-runtime", "-e", program).stdout,
                self.cli("--target=" + target, "--compat", "-e", program).stdout,
            )
        for effect in ("count", "step"):
            code = f'print(collectgarbage("{effect}"))'
            self.assertNotEqual(
                json.loads(self.cli("--report-json", "-e", code).stdout)["mode"],
                "direct",
            )

    def test_traced_collection(self):
        for name, cycles, cleared, finalized in (
            ("collection", 10, 11, 2),
            ("root_lifetimes", 7, 4, 1),
        ):
            src = ROOT / f"tests/proofs/{name}.lua"
            report = json.loads(self.cli("--report-json", src).stdout)
            self.assertEqual(report["mode"], "direct")
            path = report["paths"][0]
            self.assertEqual(path["traced_collections"], cycles)
            self.assertEqual(path["cleared_weak_entries"], cleared)
            self.assertEqual(path["collected_finalizers"], finalized)
            reference = subprocess.check_output([REF, src], text=True)
            for mode in ("--no-runtime", "--compat"):
                self.assertEqual(self.cli("run", mode, src).stdout, reference)
        for op in (
            "print(w.k==nil)",
            "collectgarbage('step')",
            "setmetatable(w,nil)",
            "collectgarbage('stop')",
        ):
            source = 'local w=setmetatable({},{__mode="v"}); w.k={}; ' + op
            self.assertNotEqual(
                json.loads(self.cli("--report-json", "-e", source).stdout)["mode"],
                "direct",
            )
        for code in (
            'local t={};local w=setmetatable({t},{__mode="v"}); t=nil; local function f() collectgarbage() end; f();print(w[1])',
            'local mt={__mode="v"};local w=setmetatable({},mt);mt.__mode=nil',
            'collectgarbage("stop");local w=setmetatable({},{__mode="v"}); local d=coroutine.create(function() local t={};w.x=t;pcall(coroutine.yield) end);coroutine.resume(d);collectgarbage();print(w.x==nil)',
            'collectgarbage("stop");local w=setmetatable({},{__gc=function() collectgarbage("step") end});w=nil;collectgarbage()',
        ):
            self.assertNotEqual(
                json.loads(self.cli("--report-json", "-e", code).stdout)["mode"],
                "direct",
            )
            self.assertEqual(
                self.cli("-e", code).stdout, self.cli("--compat", "-e", code).stdout
            )

    def test_thread_roots(self):
        for name in ("thread_roots", "live_threads"):
            path = ROOT / f"tests/proofs/{name}.lua"
            report = json.loads(self.cli("--report-json", path).stdout)
            self.assertEqual(report["mode"], "direct")
            facts = report["paths"][0]
            self.assertGreater(facts["traced_callers"], 2)
            self.assertGreater(facts["traced_threads"], 2)
            self.assertGreater(facts["cleared_weak_entries"], 2)
            reference = subprocess.check_output([REF, path], text=True)
            for mode in ("--no-runtime", "--compat"):
                self.assertEqual(self.cli("run", mode, path).stdout, reference)
        automatic = """
local w=setmetatable({},{__mode="v"})
local d=coroutine.create(function() local t={};w.x=t;coroutine.yield() end)
coroutine.resume(d)
collectgarbage()
print(w.x==nil)
"""
        self.assertEqual(self.cli("--no-runtime", "-e", automatic).stdout, "false\n")

    def test_generator_fusion(self):
        src = ROOT / "tests/proofs/generators.lua"
        report = json.loads(self.cli("--report-json", src).stdout)
        self.assertEqual(report["mode"], "direct")
        for path in report["paths"]:
            self.assertEqual(path["fused_generators"], 4)
            self.assertEqual(path["yields"], 0)
        for n in ("-5", "0", "1", "190", "4025"):
            result = self.cli("run", "--no-runtime", src, "--", n)
            self.assertEqual(
                result.stdout, self.cli("run", "--compat", src, "--", n).stdout
            )
        src = ROOT / "tools/workloads/generator.lua"
        p = self.cli("run", "--no-runtime", "--profile", src, "--", "20000")
        self.assertEqual(json.loads(p.stderr)["buffers"]["allocated"], 0)
        self.assertEqual(
            p.stdout,
            subprocess.check_output([REF, src, "20000"], text=True, timeout=15),
        )
        dynamic = ROOT / "tests/mixed/generators.lua"
        self.assertNotEqual(
            json.loads(self.cli("--report-json", dynamic).stdout)["mode"], "direct"
        )

    def test_rooted_finalizers(self):
        path = ROOT / "tests/proofs/rooted_shutdown.lua"
        plan = json.loads(self.cli("--report-json", path).stdout)
        self.assertEqual(plan["paths"][0]["rooted_at_shutdown"], 2)
        expected = "0\ttrue\n7\nrelease\tsecond\t7\nrelease\tfirst\t10\n"
        for policy in ("--compat", "--no-runtime"):
            self.assertEqual(self.cli("run", policy, path).stdout, expected)
        for action in ("o=nil", "o=nil;print('after')", "collectgarbage('step')"):
            source = "local o=setmetatable({},{__gc=function() print(1) end});" + action
            self.assertNotEqual(
                json.loads(self.cli("--report-json", "-e", source).stdout)["mode"],
                "direct",
            )

    def test_frame_reflection(self):
        for script in ("paused_frames", "active_frames"):
            path = ROOT / f"tests/proofs/{script}.lua"
            plan = json.loads(self.cli("--report-json", path).stdout)
            self.assertEqual(plan["mode"], "direct")
            facts = plan["paths"][0]
            self.assertGreater(facts["frame_queries"], 0)
            self.assertGreater(facts["local_writes"], 0)
            self.assertEqual(facts["suspended_queries"] > 0, script == "paused_frames")
            ref = subprocess.check_output([REF, path], text=True)
            for mode in ("--no-runtime", "--compat"):
                self.assertEqual(self.cli("run", mode, path).stdout, ref)
            self.assertNotEqual(
                json.loads(self.cli("--report-json", "--strip", path).stdout)["mode"],
                "direct",
            )
        for source in (
            "local function f() return debug.getlocal(2,1) end;print(pcall(f))",
            "local co=coroutine.create(function() pcall(coroutine.yield,41) end);coroutine.resume(co);print(debug.getinfo(co,1).what)",
            "local function read() return debug.getinfo(1) end;local ok,v=pcall(read);print(ok,v.what)",
            "debug.sethook(function()end,'l');print(debug.getinfo(1).what);debug.sethook()",
        ):
            self.assertNotEqual(
                json.loads(self.cli("--report-json", "-e", source).stdout)["mode"],
                "direct",
            )
            self.assertEqual(
                self.cli("-e", source).stdout, self.cli("--compat", "-e", source).stdout
            )

    def test_explicit_resume(self):
        src = ROOT / "tests/proofs/resume_loop.lua"
        mixed = ROOT / "tests/mixed/resume_mismatch.lua"
        report = json.loads(self.cli("--report-json", src).stdout)
        self.assertEqual(report["mode"], "direct")
        for choice in report["paths"]:
            self.assertEqual(choice["fused_resumes"], 3)
        self.assertNotEqual(
            json.loads(self.cli("--report-json", mixed).stdout)["mode"], "direct"
        )
        for n in ("-3", "0", "1", "12", "2400"):
            for f in (src, mixed):
                expected = subprocess.check_output([REF, f, n], text=True, timeout=10)
                self.assertEqual(self.cli("run", f, "--", n).stdout, expected)

    def test_redirected_loop_stores(self):
        for target in ("dst", "setmetatable({},{__newindex=dst})"):
            for op in ("t.x=i", "t[1]=i", "t[key]=i"):
                code = f"""local dst={{}}
local mt={{__newindex={target}}}
local key='x'
for i=1,math.tointeger(arg[1]) or 999 do
    local t=setmetatable({{}},mt)
    {op}
end
print(dst.x,dst[1])"""
                with self.subTest(target=target, op=op):
                    self.assertNotEqual(
                        json.loads(self.cli("--report-json", "-e", code).stdout)[
                            "mode"
                        ],
                        "direct",
                    )
                    for n in ("0", "1", "7"):
                        args = ("-e", code, "--", n)
                        self.assertEqual(
                            self.cli(*args).stdout, self.cli("--compat", *args).stdout
                        )

    def test_inlined_records(self):
        path = ROOT / "tools/workloads/vectors.lua"
        report = json.loads(self.cli("--report-json", path).stdout)
        self.assertEqual(report["mode"], "direct")
        for branch in report["paths"]:
            self.assertGreater(branch["inlined_loop_calls"], 0)
            self.assertGreater(branch["metamethod_calls"], 0)
        for n in ("-5", "0", "2.5", "12345"):
            run = self.cli("run", "--profile", "--no-runtime", path, "--", n)
            self.assertEqual(
                run.stdout, self.cli("run", "--compat", path, "--", n).stdout
            )
            self.assertEqual(json.loads(run.stderr)["buffers"]["allocated"], 0)
        for effect in (
            "t.x=t.x+1",
            "rawset(t,'x',i)",
            "t.x=p",
            "x=x+1",
            "setmetatable(t,p)",
            "t[i]=i",
            "collectgarbage('step')",
            "setmetatable(p,{__gc=f})",
            "debug.setupvalue(f,1,42)",
            "local g=function() return i end; t.x=g",
        ):
            source = f"""local x=0
            local t={{x=1}}
            local function f(t,i)
                local p={{x=i}}
                {effect}
                return p.x
            end
            local s=0
            for j=1,600 do s=s+f(t,j) end
            print(s,t.x)"""
            with self.subTest(effect=effect):
                plan = json.loads(self.cli("--report-json", "-e", source).stdout)
                self.assertNotEqual(plan["mode"], "direct")

    def test_replacement_identity(self):
        src = ROOT / "tests/proofs/value_records.lua"
        report = json.loads(self.cli("--report-json", src).stdout)
        for path in report["paths"]:
            self.assertEqual(path["record_replacements"], 2)
        edges = ROOT / "tests/mixed/value_record_edges.lua"
        for n in ("-2", "0", "1", "7", "513"):
            for path in (src, edges):
                actual = self.cli("run", path, "--", n)
                self.assertEqual(
                    actual.stdout,
                    subprocess.check_output([REF, path, n], text=True, timeout=15),
                )
        for effect in (
            "print(current==initial)",
            "print(rawequal(current,initial))",
            "current.x=7;print(initial.x)",
            "initial.x=8;print(current.x)",
            "local q={[initial]=1};print(q[current])",
            "setmetatable(current,{})",
        ):
            code = (
                "local initial={x=4};local current=initial;for i=1,math.tointeger(arg[1]) or 0 do current={x=current.x+i} end;"
                + effect
            )
            with self.subTest(effect=effect):
                self.assertNotEqual(
                    json.loads(self.cli("--report-json", "-e", code).stdout)["mode"],
                    "direct",
                )

    def test_bounded_recursion(self):
        src = ROOT / "tests/proofs/recurrence.lua"
        data = json.loads(self.cli("--compat", "--report-json", src).stdout)
        self.assertEqual(
            [f["recursive_parameter"] for f in data["functions"]], [None, 0, 1, 0]
        )
        self.assertEqual(
            self.cli("run", "--no-runtime", src).stdout,
            self.cli("run", "--compat", src).stdout,
        )
        mixed = ROOT / "tests/mixed/recurrence.lua"
        profile = self.cli("run", "--profile", mixed)
        expected = subprocess.check_output([REF, mixed], text=True)
        self.assertEqual(profile.stdout, expected)
        counts = json.loads(profile.stderr)["functions"][1]
        self.assertGreater(counts["entries"], 4000)
        self.assertGreater(counts["fast_entries"], 0)
        types = json.loads(self.cli("--report-json", mixed).stdout)["functions"]
        for f in types:
            if f["name_hint"] in ("mutable", "progress"):
                self.assertIsNone(f["recursive_parameter"])
        code = """local function sum(x,n)
            if n<1 then return x end
            return sum(x+n,n-1)+1
        end
        print(sum(0,math.tointeger(arg[1]) or 7))"""
        for n, mode in (
            ("-1", "direct"),
            ("128", "direct"),
            ("129", "runtime"),
            ("4000", "runtime"),
        ):
            got = self.cli("--profile", "-e", code, "--", n)
            self.assertEqual(json.loads(got.stderr)["mode"], mode)
            self.assertEqual(
                got.stdout, self.cli("--compat", "-e", code, "--", n).stdout
            )

    def test_dictionary_order(self):
        src = ROOT / "tests/proofs/map_totals.lua"
        data = json.loads(self.cli("--report-json", src).stdout)
        self.assertEqual(data["paths"][0]["dictionary_reductions"], 2)
        for arg in ("", "a", "abc def a a a", "X Y Z X Y y z" * 25):
            self.assertEqual(
                self.cli("run", "--no-runtime", src, "--", arg).stdout,
                self.cli("run", "--compat", src, "--", arg).stdout,
            )
        for effect in (
            "s=s*2+v",
            "s=v-s",
            "s=s//v",
            "print(k)",
            "t[k]=9",
            "s=s+v;n=n+s",
            "if v>0 then s=s+v end",
            "s=s+v/2",
            "s=s+v; s=s*2",
        ):
            code = (
                'local t={};for w in ("abc"):gmatch(".") do t[w]=1 end;local s,n=0,0;for k,v in pairs(t) do '
                + effect
                + " end print(s,n)"
            )
            with self.subTest(effect=effect):
                self.assertNotEqual(
                    json.loads(self.cli("--report-json", "-e", code).stdout)["mode"],
                    "direct",
                )

    def test_native_dictionaries(self):
        src = ROOT / "tests/proofs/dictionary.lua"
        data = json.loads(self.cli("--report-json", src).stdout)
        self.assertEqual(data["mode"], "direct")
        self.assertEqual(data["paths"][0]["dictionaries"], 4)
        for s in ("", "red red Blue", "RED GrEEn BluE", "blue" * 1300):
            actual = self.cli("run", "--profile", "--no-runtime", src, "--", s)
            reference = subprocess.check_output([REF, src, s], text=True)
            self.assertEqual(actual.stdout, reference)
            buffers = json.loads(actual.stderr)["buffers"]
            self.assertEqual(buffers["allocated"], buffers["released"])
            self.assertEqual(buffers["live_bytes"], 0)
        freq = ROOT / "tools/workloads/frequency.lua"
        run = self.cli("run", "--profile", "--no-runtime", freq)
        self.assertEqual(
            run.stdout.strip(), "198000\t66000\t66000\t22000\t22000\t22000"
        )
        self.assertEqual(json.loads(run.stderr)["buffers"]["allocated"], 4)
        for stmt in (
            "t[w]=nil",
            "t[w]=true",
            "t[w]=1.25",
            "t[w]={}",
            "t[1]=1",
            "setmetatable(t,{})",
            "print(next(t))",
            "t[w]=rawget(t,w)",
        ):
            code = 'local t={};for w in ("abc"):gmatch(".") do t[w]=1; ' + stmt + " end"
            with self.subTest(stmt=stmt):
                self.assertNotEqual(
                    json.loads(self.cli("--report-json", "-e", code).stdout)["mode"],
                    "direct",
                )
        code = 'local t={};for w in ("aa"):gmatch(".") do print(t.a); t[w]=1 end'
        self.assertEqual(self.cli("-e", code).stdout, "nil\n1\n")

    def test_append_buffers(self):
        path = ROOT / "tests/proofs/append.lua"
        plan = json.loads(self.cli("--report-json", path).stdout)
        self.assertTrue(all(p["growable_arrays"] == 4 for p in plan["paths"]))
        for n in ("-1", "0", "17", "32", "1035", "80001"):
            actual = self.cli("run", "--profile", "--no-runtime", path, "--", n)
            expected = subprocess.check_output([REF, path, n], text=True)
            self.assertEqual(actual.stdout, expected)
            usage = json.loads(actual.stderr)["buffers"]
            self.assertEqual(usage["allocated"], usage["released"])
            self.assertEqual(usage["live_bytes"], 0)
            self.assertLess(usage["allocated"], 64)
        for body in (
            "local k=#a+1; table.insert(a,i); a[k]=42",
            "local k=#a+1; for j=1,3 do a[k]=j end",
            "if i%2==0 then table.insert(a,i) else table.insert(a,false) end",
            "table.insert(a,i); table.insert(a,1,i)",
            "local old=a[1]; table.insert(a,i); if old then sum=sum+old end",
            "table.insert(a,i); a[i+2]=i",
            "table.insert(a,i); a[i]=nil",
            "table.insert(a,i); print(a[1])",
        ):
            code = f"local a,sum={{}},0;for i=1,400 do {body} end print(a[1],a[3],sum)"
            with self.subTest(body=body):
                self.assertNotEqual(
                    json.loads(self.cli("--report-json", "-e", code).stdout)["mode"],
                    "direct",
                )
                self.assertEqual(
                    self.cli("-e", code).stdout, self.cli("--compat", "-e", code).stdout
                )

    def test_bulk_arrays(self):
        src = ROOT / "tests/proofs/bulk_arrays.lua"
        report = json.loads(self.cli("--report-json", src).stdout)
        self.assertEqual(report["mode"], "direct")
        self.assertTrue(
            all(
                p["array_moves"] == 7 and p["array_sorts"] == 4 for p in report["paths"]
            )
        )
        for n in ("-1", "0", "1", "16", "17", "31", "32", "33", "1051", "8195"):
            result = self.cli("run", "--no-runtime", "--profile", src, "--", n)
            self.assertEqual(
                result.stdout,
                subprocess.check_output([REF, src, n], text=True),
            )
            counters = json.loads(result.stderr)["buffers"]
            self.assertEqual(counters["allocated"], counters["released"])
            self.assertEqual(counters["live_bytes"], 0)
        code = """local a={}
for i=1,450 do a[i]=450-i end
local calls=0
table.sort(a,function(x,y) calls=calls+1;return x<y end)
print(calls>0,a[1])"""
        self.assertNotEqual(
            json.loads(self.cli("--report-json", "-e", code).stdout)["mode"], "direct"
        )
        self.assertEqual(self.cli("-e", code).stdout, "true\t0\n")

    def test_record_arrays(self):
        src = ROOT / "tests/proofs/columns.lua"
        data = json.loads(self.cli("--report-json", src).stdout)
        self.assertEqual(data["mode"], "direct")
        for path in data["paths"]:
            self.assertEqual(path["record_arrays"], 3)
            self.assertEqual(path["arrays"], 8)
            self.assertEqual(path["boolean_arrays"], 1)
        for n in ("-1", "0", "1", "2", "40", "1900"):
            self.assertEqual(
                self.cli("run", "--no-runtime", src, "--", n).stdout,
                self.cli("run", "--compat", src, "--", n).stdout,
            )
        particles = ROOT / "tools/workloads/particles.lua"
        result = self.cli("run", "--no-runtime", "--profile", particles, "--", "3000")
        self.assertEqual(
            result.stdout, self.cli("run", "--compat", particles, "--", "3000").stdout
        )
        usage = json.loads(result.stderr)["buffers"]
        self.assertEqual(usage["allocated"], 4)
        self.assertEqual(usage["released"], 4)
        self.assertEqual(usage["peak_bytes"], 3000 * 32)
        for row, extra in (
            ("shared", ""),
            ("{x=i}", "t[i].x=nil"),
            ("{x=i}", "t[i].y=42"),
            ("{x=i}", "setmetatable(t[i],{})"),
            ("{x=i}", "t[i].x=0.5"),
            ("{x=i}", "t[i]={x=i+1}"),
            ("{x=i}", "t[i][t[i]]=true"),
            ("{x=i}", "rawset(t[i],'x',{})"),
            ("{x=i}", "local z=table.concat(t)"),
            ("{x={i}}", ""),
            ("setmetatable({x=i},{})", ""),
        ):
            example = f"local t,shared={{}},{{x=7}};for i=1,400 do t[i]={row} end; for i=1,400 do {extra} end;print(#t)"
            with self.subTest(row=row, extra=extra):
                self.assertNotEqual(
                    json.loads(self.cli("--report-json", "-e", example).stdout)["mode"],
                    "direct",
                )

    def test_neighbor_indices(self):
        src = ROOT / "tests/proofs/neighbors.lua"
        report = json.loads(self.cli("--report-json", src).stdout)
        self.assertEqual(report["mode"], "direct")
        for path in report["paths"]:
            self.assertGreaterEqual(path["affine_accesses"], 5)
        for n in ("-9", "0", "1", "2", "3", "90", "1200"):
            self.assertEqual(
                self.cli("run", "--no-runtime", src, "--", n).stdout,
                self.cli("run", "--compat", src, "--", n).stdout,
            )
        guarded = ROOT / "tests/mixed/index_guard.lua"
        info = json.loads(self.cli("--report-json", guarded).stdout)
        self.assertTrue(info["conditional"])
        self.assertEqual(info["paths"][0]["inputs"][0]["minimum"], -(2**63) + 1)
        for opt in ("-O0", "-O3"):
            exe = self.work / "index"
            self.cli(opt, "--profile", guarded, "-o", exe)
            result = subprocess.run(
                [exe, str(-(2**63))],
                text=True,
                capture_output=True,
                check=False,
                timeout=8,
            )
            self.assertEqual(result.returncode, 1)
            self.assertEqual(result.stdout, "before\n")
            self.assertIn("nil value", result.stderr)
            self.assertEqual(
                json.loads(result.stderr.splitlines()[-1])["mode"], "runtime"
            )
        for key in ("i-1", "i+1", "#t-i", "#t-i+2", "2*i", "i+0x7fffffffffffffff"):
            with self.subTest(key=key):
                code = (
                    "local n=math.tointeger(arg[1]) or 300;local t={};for i=1,n do t[i]=i end;for i=1,n do t["
                    + key
                    + "]=4 end;print(#t)"
                )
                self.assertNotEqual(
                    json.loads(self.cli("--report-json", "-e", code).stdout)["mode"],
                    "direct",
                )

    def test_flag_buffers(self):
        sieve = ROOT / "tools/workloads/sieve.lua"
        plan = json.loads(self.cli("--report-json", sieve).stdout)
        self.assertEqual(plan["mode"], "direct")
        for p in plan["paths"]:
            self.assertEqual(p["boolean_arrays"], 1)
        for size in ("-2", "0", "1", "2", "50", "2000", "1000000"):
            result = self.cli("run", "--no-runtime", "--profile", sieve, "--", size)
            usage = json.loads(result.stderr)["buffers"]
            self.assertEqual(usage["live_bytes"], 0)
            self.assertEqual(usage["peak_bytes"], max(0, int(size)))
            self.assertEqual(usage["allocated"], usage["released"])
            self.assertEqual(
                result.stdout,
                subprocess.check_output([REF, sieve, size], text=True),
            )
        flags = ROOT / "tests/proofs/flags.lua"
        for n in ("0", "2", "3", "60", "4097"):
            self.assertEqual(
                self.cli("run", "--no-runtime", flags, "--", n).stdout,
                self.cli("run", "--compat", flags, "--", n).stdout,
            )
        for body in (
            "for i=2,n do t[i]=false end",
            "for i=1,n,2 do t[i]=true end",
            "for i=1,n do if i>1 then t[i]=true end end",
            "for i=1,n do t[i]=true end; for i=1,n do if i%2==1 then t[i]=1 end end",
            "for i=1,n do t[i]=true end; print(table.concat(t))",
            "for i=1,n do t[i]=true end; for i=0,n do for j=1,n,i do t[j]=false end end",
        ):
            script = (
                "local n=math.tointeger(arg[1]) or 340; local t={};"
                + body
                + "; print(#t)"
            )
            with self.subTest(body=body):
                self.assertNotEqual(
                    json.loads(self.cli("--report-json", "-e", script).stdout)["mode"],
                    "direct",
                )

    def test_field_branches(self):
        src = ROOT / "tests/proofs/field_joins.lua"
        plan = json.loads(self.cli("--report-json", src).stdout)
        self.assertEqual(plan["mode"], "direct")
        for p in plan["paths"]:
            self.assertGreaterEqual(p["branch_depth"], 3)
            self.assertGreater(p["field_merges"], 0)
        for n in ("-6", "0", "1", "2", "10", "33", "81", "1211"):
            expected = subprocess.check_output([REF, src, n], text=True)
            self.assertEqual(
                self.cli("run", "--no-runtime", src, "--", n).stdout, expected
            )
        for assignment in (
            "t.x=nil",
            "t.q=i",
            "t.x=0.5",
            't.x="word"',
            "rawset(t,'x',123)",
        ):
            source = (
                "local t={x=1}; for i=1,math.tointeger(arg[1]) or 600 do if i%3==1 then "
                + assignment
                + " end end print(t.x,t.q)"
            )
            with self.subTest(assignment=assignment):
                self.assertNotEqual(
                    json.loads(self.cli("--report-json", "-e", source).stdout)["mode"],
                    "direct",
                )
                expected = subprocess.check_output([REF, "-e", source], text=True)
                self.assertEqual(self.cli("-e", source).stdout, expected)

    def test_record_commit(self):
        src = ROOT / "tests/proofs/field_updates.lua"
        report = json.loads(self.cli("--report-json", src).stdout)
        self.assertTrue(all(p["carried_fields"] > 0 for p in report["paths"]))
        for n in ("-2", "0", "1", "27", "151"):
            expected = subprocess.check_output([REF, src, n], text=True, timeout=15)
            self.assertEqual(
                self.cli("run", "--no-runtime", src, "--", n).stdout, expected
            )
        mutable = ROOT / "tests/mixed/field_updates.lua"
        report = json.loads(self.cli("--report-json", mutable).stdout)
        self.assertEqual(report["functions"][1]["loops"][0]["updated_fields"], 2)
        profile = self.cli("run", "--profile", mutable)
        entries = {e["id"]: e for e in json.loads(profile.stderr)["functions"]}
        self.assertEqual(entries[1]["fast_loops"], 2)
        self.assertGreater(entries[1]["loop_attempts"], entries[1]["fast_loops"])
        self.assertTrue(profile.stdout.splitlines()[1].startswith("false\t202\t"))
        self.assertEqual(
            profile.stdout,
            subprocess.check_output([REF, mutable], text=True, timeout=15),
        )

    def test_unused_callback_parameters(self):
        path = ROOT / "tests/mixed/callback_arguments.lua"
        facts = json.loads(self.cli("--report-json", path).stdout)["functions"]
        self.assertEqual(
            [f["unguarded_parameters"] for f in facts[1:7]],
            [[2], [1], [1, 3], [], [], []],
        )
        run = self.cli("run", "--profile", path)
        self.assertEqual(
            run.stdout,
            subprocess.check_output([REF, path], text=True),
        )
        f = {item["id"]: item for item in json.loads(run.stderr)["functions"]}
        self.assertEqual(f[1]["fast_entries"], 3)
        self.assertEqual(f[2]["fast_entries"], 1)
        self.assertEqual(f[3]["fast_entries"], 2)

    def test_inherited_fields(self):
        path = ROOT / "tests/mixed/inherited.lua"
        expected = subprocess.check_output([REF, path], text=True)
        for opt in ("-O0", "-Os", "-O3"):
            run = self.cli("run", opt, "--profile", path)
            self.assertEqual(run.stdout, expected)
            functions = {f["id"]: f for f in json.loads(run.stderr)["functions"]}
            for i in (1, 2):
                self.assertEqual(functions[i]["entries"], 4)
                self.assertEqual(functions[i]["fast_entries"], 2)
            self.assertEqual(functions[3]["loop_attempts"], 2)
            self.assertEqual(functions[3]["fast_loops"], 1)

    def test_error_argument_decisions(self):
        path = self.work / "messages.lua"
        path.write_text("""
local function handle(e) print("handler",type(e),e);return e end
local text=arg[1]
if text==nil then print("missing");return end
print(#text)
print(xpcall(error,handle,text,0))
print(xpcall(error,handle,text,0))
""")
        report = json.loads(self.cli("--report-json", "--no-runtime", path).stdout)
        self.assertEqual(report["mode"], "direct")
        paths = report["paths"]
        self.assertEqual(len(paths), 3)
        self.assertEqual(
            {p["inputs"][-1]["type"] for p in paths}, {"match", "other", "nil"}
        )
        self.assertEqual(
            [p["inputs"][-1]["conversion"] for p in paths].count("memory-error"), 2
        )
        exe = self.work / "messages"
        self.cli("--no-runtime", "--profile", path, "-o", exe)
        for args in ([], [""], ["not enough memory"], ["ordinary"]):
            run = self.cli("run", "--compat", path, "--", *args)
            actual = subprocess.run(
                [exe, *args], check=True, capture_output=True, text=True, timeout=10
            )
            self.assertEqual(actual.stdout, run.stdout)
            choice = paths[json.loads(actual.stderr)["path"]]["inputs"][-1]
            expected = (
                "nil"
                if not args
                else "match"
                if args[0] == "not enough memory"
                else "other"
            )
            self.assertEqual(choice["type"], expected)

    def test_inherited_sequence_guards(self):
        path = ROOT / "tests/mixed/sequence_chain.lua"
        reference = subprocess.check_output([REF, path], text=True)
        run = self.cli("run", "--profile", path)
        self.assertEqual(run.stdout, reference)
        profile = json.loads(run.stderr)
        self.assertEqual(profile["inherited_sequences"], 4)
        functions = {f["id"]: f for f in profile["functions"]}
        self.assertEqual(functions[1]["entries"], 8)
        self.assertEqual(functions[1]["fast_entries"], 4)
        self.assertEqual(functions[2]["fast_entries"], 3)
        trace = self.work / "inherit.jsonl"
        trace.write_text(run.stderr)
        text = self.cli("--profile-report", trace, path).stdout
        self.assertIn("Inherited arrays resolved at entry  4", text)
        del profile["inherited_sequences"]
        trace.write_text(json.dumps(profile))
        for flag in ("--profile-report", "--profile-use"):
            with self.subTest(flag=flag):
                with self.assertRaises(subprocess.CalledProcessError) as error:
                    self.cli(flag, trace, path)
                self.assertIn(
                    "invalid inherited_sequences in profile", error.exception.stderr
                )

    def test_borrowed_inputs(self):
        path = ROOT / "tests/mixed/borrowed_inputs.lua"
        facts = json.loads(self.cli("--report-json", path).stdout)["functions"]
        self.assertEqual(facts[1]["string_inputs"], 1)
        self.assertTrue(facts[5]["sequence_inputs"])
        self.assertGreater(facts[6]["guarded_variants"], 0)
        expected = subprocess.check_output([REF, path], text=True)
        for opt in ("-O0", "-O3", "-Os"):
            run = self.cli("run", "--profile", opt, path)
            self.assertEqual(run.stdout, expected)
            data = json.loads(run.stderr)
            self.assertEqual(data["interpreter_transfers"], 0)
            counts = {f["id"]: f for f in data["functions"]}
            for i in range(1, 9):
                self.assertGreater(counts[i]["fast_entries"], 0)
                self.assertLess(counts[i]["fast_entries"], counts[i]["entries"])
            self.assertTrue(all(entry["types"] for entry in data["samples"]))

    def test_loop_iterator_guards(self):
        src = ROOT / "tools/workloads/ipairs.lua"
        report = json.loads(self.cli("--report-json", src).stdout)
        sites = report["functions"][1]["loops"]
        self.assertEqual(len(sites), 2)
        self.assertTrue(all(s["iterator"] for s in sites))
        result = self.cli("run", "--profile", src, "--", "9")
        self.assertEqual(json.loads(result.stderr)["functions"][1]["fast_loops"], 18)
        fixture = ROOT / "tests/mixed/iterators.lua"
        result = self.cli("run", "--profile", fixture)
        self.assertEqual(
            result.stdout,
            subprocess.check_output([REF, fixture], text=True, timeout=15),
        )
        counters = json.loads(result.stderr)["functions"][1]
        self.assertGreater(counters["fast_loops"], 0)
        self.assertGreater(counters["loop_attempts"], counters["fast_loops"])

    def test_loop_helper_captures(self):
        src = ROOT / "tools/workloads/closure.lua"
        result = self.cli("run", "--profile", src, "--", "101")
        entries = json.loads(result.stderr)["functions"]
        self.assertEqual([f["id"] for f in entries], [0, 2])
        self.assertEqual(entries[-1]["fast_loops"], 3)
        self.assertEqual(
            result.stdout,
            subprocess.check_output([REF, src, "101"], text=True, timeout=15),
        )
        fixture = ROOT / "tests/mixed/helper_capture.lua"
        result = self.cli("run", "--profile", fixture)
        self.assertEqual(
            result.stdout,
            subprocess.check_output([REF, fixture], text=True, timeout=15),
        )
        by_id = {v["id"]: v for v in json.loads(result.stderr)["functions"]}
        self.assertGreater(by_id[2]["fast_loops"], 0)
        self.assertLess(by_id[2]["fast_loops"], by_id[2]["loop_attempts"])

    def test_guarded_helper_branches(self):
        path = ROOT / "tests/mixed/inline_guards.lua"
        expected = subprocess.check_output([REF, path], text=True)
        for opt in ("-O0", "-O3", "-Os"):
            run = self.cli("run", "--profile", opt, path)
            self.assertEqual(run.stdout, expected)
            functions = json.loads(run.stderr)["functions"]
            process = next(f for f in functions if f["id"] == 3)
            self.assertEqual(process["loop_attempts"], 7)
            self.assertEqual(process["fast_loops"], 3)

    def test_profile_explanation(self):
        path = ROOT / "tools/workloads/closure.lua"
        trace = self.work / "a run.jsonl"
        result = self.cli("run", "--profile", path, "--", "12")
        trace.write_text("application log\n" + result.stderr)
        output = self.work / "summary.txt"
        self.cli(
            "--profile-report",
            trace,
            "--profile-report=" + str(trace),
            path,
            "-o",
            output,
        )
        text = output.read_text()
        for fragment in (
            "Runs 2",
            "closure.lua:8",
            "batch",
            "6 / 6",
            "heap size",
            "pc 4",
        ):
            self.assertIn(fragment, text)
        data = json.loads(self.cli("--report-json", path).stdout)
        self.assertEqual(data["blocker"]["id"], 0)
        self.assertEqual(data["blocker"]["line"], 14)
        self.assertEqual(data["functions"][1]["name_hint"], "apply")
        self.assertEqual(data["key"], json.loads(result.stderr)["key"])
        for bad in (
            ROOT / "tools/workloads/fields.lua",
            ROOT / "tests/fixtures/lua55.lua",
        ):
            error = subprocess.run(
                [CLI, "--profile-report", trace, bad, "-o", output],
                capture_output=True,
                check=False,
                timeout=30,
            )
            self.assertNotEqual(error.returncode, 0)
            self.assertIn(b"does not match", error.stderr)
            self.assertEqual(output.read_text(), text)
        for mode in ("--profile-use", "--profile-report"):
            saved = trace.read_bytes()
            error = subprocess.run(
                [CLI, mode, trace, path, "-o", trace],
                capture_output=True,
                check=False,
                timeout=30,
            )
            self.assertNotEqual(error.returncode, 0)
            self.assertEqual(trace.read_bytes(), saved)

    def test_mixed_profile_modes(self):
        path = ROOT / "tests/mixed/conditional.lua"
        direct = self.cli("run", "--profile", path, "--", "5", "10")
        dynamic = self.cli("run", "--profile", path, "--", "bad")
        trace = self.work / "both"
        trace.write_text(direct.stderr + dynamic.stderr)
        text = self.cli("--profile-report", trace, path).stdout
        self.assertIn("Direct 1", text)
        self.assertIn("Interpreter transfers 1", text)
        self.assertIn("Native buffers", text)
        for invalid in ('{"event":"flua-profile","mode":"runtime"}', "{}", "not JSON"):
            trace.write_text(invalid)
            result = subprocess.run(
                [CLI, "--profile-report", trace, path],
                capture_output=True,
                check=False,
                timeout=30,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(b"profile", result.stderr)
            self.assertNotIn(b"Traceback", result.stderr)

    def test_profile_rollback(self):
        src = """local function sum(t)
        local s=0
        for i=1,4 do s=s+t[i] end
        return s
        end
        print(sum({1,2,3,4}),sum({1,2,3,"4"}))
        """
        result = self.cli("--profile", "--compat", "-e", src)
        self.assertEqual(result.stdout, "10\t10\n")
        data = json.loads(result.stderr)
        self.assertEqual(data["functions"][-1]["entries"], 2)
        self.assertEqual(data["functions"][-1]["fast_entries"], 1)
        self.assertEqual(data["functions"][-1]["loop_attempts"], 0)
        mixed = src.replace("local s=0", "assert(collectgarbage('count')>0); local s=0")
        result = self.cli("--profile", "--compat", "-e", mixed)
        self.assertEqual(result.stdout, "10\t10\n")
        data = json.loads(result.stderr)
        self.assertEqual(data["functions"][-1]["loop_attempts"], 2)
        self.assertEqual(data["functions"][-1]["fast_loops"], 1)
        p = self.cli("--profile", "-e", "print(tonumber(arg[1]))", "--", "4.5")
        self.assertEqual(p.stdout, "4.5\n")
        self.assertEqual(json.loads(p.stderr)["mode"], "direct")

    def test_callsite_predictions(self):
        name = ROOT / "tools/workloads/signature.lua"
        report = json.loads(self.cli("--report-json", name).stdout)
        self.assertIn("fffi", report["functions"][1]["callsite_signatures"])
        result = self.cli("run", "--profile", name, "--", "20000")
        self.assertEqual(json.loads(result.stderr)["functions"][-1]["fast_entries"], 1)
        code = """local function f(x,y,z,n) return x*n + y - z end
        local function other(x,y,z,n) return x*y*z/n end
        local picked=f
        if arg[2] then picked=other end
        print(picked(0.125,2.5,7.0,tonumber(arg[1]) or "4"))"""
        path = self.work / "predict.lua"
        path.write_text(code)
        for args in (["4"], ["bad"], ["6.5"], ["4", "other"]):
            out = self.cli("-e", code, "--", *args)
            reference = subprocess.check_output(
                [REF, path, *args], text=True, timeout=15
            )
            self.assertEqual(out.stdout, reference)

    def test_numeric_feedback(self):
        name = ROOT / "tools/workloads/feedback.lua"
        report = json.loads(self.cli("--report-json", name).stdout)
        self.assertEqual(report["functions"][1]["loop_signature"], "fffi")
        self.assertIn("fffi", report["functions"][1]["callsite_signatures"])
        default = self.cli("run", "--profile", name, "--", "20000")
        self.assertEqual(json.loads(default.stderr)["functions"][-1]["fast_entries"], 1)
        self.assertIn("fnni", report["functions"][1]["numeric_guards"])
        for args in (
            ["20000", "0.125", "2", "7.0"],
            ["20000", "0.125", "2", "7"],
            ["123", "0.125", "9223372036854775807", "-9007199254740993"],
        ):
            sample = self.cli("run", "--profile", name, "--", *args)
            self.assertEqual(
                json.loads(sample.stderr)["functions"][-1]["fast_entries"], 1
            )
            self.assertEqual(
                sample.stdout,
                subprocess.check_output([REF, name, *args], text=True),
            )
        args = ["20000", "2", "2.5", "7.0"]
        sample = self.cli("run", "--profile", name, "--", *args)
        event = json.loads(sample.stderr)
        self.assertEqual(event["functions"][-1]["fast_entries"], 0)
        self.assertEqual(
            event["samples"], [{"id": 1, "pc": -1, "types": "iffi", "count": 1}]
        )
        log = self.work / "sample profile.json"
        log.write_text(sample.stderr)
        warm = self.cli("run", "--profile", "--profile-use", log, name, "--", *args)
        self.assertEqual(warm.stdout, sample.stdout)
        self.assertEqual(json.loads(warm.stderr)["functions"][-1]["fast_entries"], 1)
        other = self.cli(
            "run",
            "--profile-use",
            log,
            "--profile-use",
            log,
            "--profile",
            name,
            "--",
            "2.5",
        )
        self.assertEqual(other.stdout, self.cli("run", name, "--", "2.5").stdout)
        self.assertEqual(json.loads(other.stderr)["samples"][0]["types"], "ffff")
        saved = self.work / "old"
        saved.write_text("preserve")
        for bad in [sample.stderr, "{}", "not a profile"]:
            log.write_text(bad)
            err = subprocess.run(
                [CLI, "--profile-use", log, "-e", "print(21)", "-o", saved],
                capture_output=True,
                check=False,
                timeout=25,
            )
            self.assertNotEqual(err.returncode, 0)
            self.assertIn(b"profile", err.stderr)
            self.assertEqual(saved.read_text(), "preserve")

    def test_loop_feedback(self):
        src = """local v=tonumber(arg[1]);local a=tonumber(arg[2]);local b=tonumber(arg[3])
        local keep=collectgarbage("count")>0
        for i=1,100 do v=v+a*i+b end
        print(v,keep)"""
        args = ["--", "1.25", "2.5", "3"]
        before = self.cli("--profile", "-e", src, *args)
        data = json.loads(before.stderr)
        self.assertEqual(data["functions"][0]["fast_loops"], 0)
        self.assertGreater(data["samples"][0]["pc"], 0)
        path = self.work / "loop.json"
        path.write_text(before.stderr)
        after = self.cli("--profile", "--profile-use", path, "-e", src, *args)
        self.assertEqual(before.stdout, after.stdout)
        self.assertEqual(json.loads(after.stderr)["functions"][0]["fast_loops"], 1)
        fallback = self.cli("--profile-use", path, "-e", src, "--", "1", "2", "3")
        self.assertEqual(
            fallback.stdout, self.cli("-e", src, "--", "1", "2", "3").stdout
        )

    def test_record_lifetime(self):
        f = ROOT / "tests/mixed/record_lifetime.lua"
        optimized = self.cli("run", "--profile", f)
        full = self.cli("run", "--profile", "--compat", f)
        self.assertEqual(optimized.stdout, full.stdout)
        self.assertEqual(json.loads(optimized.stderr)["functions"][0]["fast_loops"], 2)
        self.assertEqual(json.loads(full.stderr)["functions"][0]["fast_loops"], 0)
        source = f.read_text()
        for effect in (
            "collectgarbage('count')",
            "setmetatable({},{__mode='v'})",
            "getmetatable('x')",
            "setmetatable({},{__gc=function() end})",
            "io.type(io.stdout)",
        ):
            result = self.cli("--report-json", "-e", effect + ";" + source)
            self.assertEqual(json.loads(result.stdout)["guarded_loops"], 0)
            self.assertEqual(json.loads(result.stdout)["guarded_functions"], 0)

    def test_utf8_guards(self):
        path = self.work / "codes.lua"
        path.write_text("""print("once")
local s=arg[1] or "λ"
local function walk(t)
    local sum=0
    for i,c in utf8.codes(t) do sum=sum+i*c end
    return sum
end
print(utf8.len(s))
local ok,value=pcall(walk,s)
print(ok,ok and value or -1)
""")
        report = json.loads(self.cli("--report-json", path).stdout)
        self.assertTrue(report["conditional"])
        self.assertTrue(
            any(
                inp.get("utf8")
                for branch in report["paths"]
                for inp in branch["inputs"]
            )
        )
        exe = self.work / "guard"
        self.cli("--profile", path, "-o", exe)
        for value in (
            b"",
            b"x",
            b"\x80",
            b"\xc2",
            b"a\x80",
            b"a\xfe",
            b"\xf0\x90\x80\x80",
            b"\xf4\x8f\xbf\xbf",
            b"\xf4\x90\x80\x80",
            b"ab\xed\xa0\x80",
            "あΩx🙂".encode(),
        ):
            with self.subTest(value=value):
                result = subprocess.run(
                    [exe, value], capture_output=True, check=True, timeout=10
                )
                ref = subprocess.check_output([REF, path, value], timeout=10)
                self.assertEqual(result.stdout, ref)
                self.assertEqual(result.stdout.count(b"once"), 1)
                self.assertEqual(
                    json.loads(result.stderr)["mode"],
                    "direct" if b"true" in ref else "runtime",
                )
        sample = self.cli(
            "run", "--profile", "--compat", ROOT / "tests/mixed/unicode.lua"
        )
        profile = json.loads(sample.stderr)
        hot = next(x for x in profile["functions"] if x["id"] == 1)
        self.assertGreater(hot["fast_loops"], 0)
        self.assertGreater(hot["loop_attempts"], hot["fast_loops"])

    def test_pattern_sequences(self):
        src = ROOT / "tests/proofs/patterns.lua"
        report = json.loads(self.cli("--report-json", src).stdout)
        self.assertEqual(report["mode"], "direct")
        self.assertEqual(report["paths"][0]["pattern_sequences"], 7)
        self.assertIn("func lua_proto_match_", self.cli("--emit-ir", src).stdout)
        for s in ("", "=13 a=4 b=45 hi=; abc=11x=345", "q=00", "x" * 1300 + "=33"):
            self.assertEqual(
                self.cli("run", "--no-runtime", src, "--", s).stdout,
                subprocess.check_output([REF, src, s], text=True),
            )
        keys = ROOT / "tests/fixtures/key_values.lua"
        run = self.cli(
            "run", "--profile", "--no-runtime", keys, "--", "data=128;rx=001;foo_3=99"
        )
        self.assertEqual(run.stdout.splitlines()[-1], "3\t228")
        self.assertEqual(json.loads(run.stderr)["buffers"]["allocated"], 0)
        guard = ROOT / "tests/mixed/decimal_guard.lua"
        for value, mode in (
            ("x=1", "direct"),
            ("a=" + "9" * 18, "direct"),
            ("a=" + "9" * 19, "runtime"),
            ("x=9223372036854775808", "runtime"),
            ("x=" + "8" * 150, "runtime"),
        ):
            run = self.cli("run", "--profile", guard, "--", value)
            self.assertEqual(json.loads(run.stderr)["mode"], mode)
            self.assertEqual(run.stdout.count("before"), 1)
            self.assertEqual(
                run.stdout,
                subprocess.check_output([REF, guard, value], text=True),
            )
        for pattern in (
            "(%a+)%a",
            "(%d*)%d",
            "(%a+)%s*%a",
            "(.*)X",
            "(.-)X",
            "(%a?)(%a+)(%a)",
        ):
            code = f'for a,b,c in ("abcdX p 123 ab X"):gmatch("{pattern}") do print(a,b,c) end'
            self.assertEqual(
                self.cli("--no-runtime", "-e", code).stdout,
                subprocess.check_output([REF, "-e", code], text=True),
            )
        for pattern in (
            "%b()",
            "(%a+)%f[%s]",
            "a*a*a*a*a",
            "()",
            "(a*)",
            "(%a+) %1",
        ):
            with self.subTest(pattern=pattern):
                code = f'for word in ("ab abc"):gmatch("{pattern}") do print(word) end'
                self.assertNotEqual(
                    json.loads(self.cli("--report-json", "-e", code).stdout)["mode"],
                    "direct",
                )

    def test_search_guards(self):
        src = ROOT / "tests/proofs/search.lua"
        data = json.loads(self.cli("--report-json", src).stdout)
        self.assertEqual(data["mode"], "direct")
        for version in data["paths"]:
            self.assertEqual(version["searches"], 5)
        for opt in ("-O0", "-O3", "-Os"):
            exe = self.work / "search"
            self.cli(opt, "--no-runtime", "--profile", src, "-o", exe)
            for s in ("", "x=3 id=7 a=word", "no match"):
                for k in (
                    "-9223372036854775808",
                    "-4",
                    "0",
                    "1",
                    "2",
                    "9223372036854775807",
                ):
                    r = subprocess.run(
                        [exe, s, k],
                        text=True,
                        check=True,
                        capture_output=True,
                        timeout=15,
                    )
                    self.assertEqual(
                        r.stdout,
                        subprocess.check_output([REF, src, s, k], text=True),
                    )
                    usage = json.loads(r.stderr)["buffers"]
                    self.assertEqual(usage["live_bytes"], 0)
                    self.assertEqual(usage["allocated"], usage["released"])
        for expr in ('s:find("x")', 's:match("(%w+)=(%d+)")'):
            code = 'local s=arg[1] or "";print(select("#",' + expr + "))"
            for value in ("x=4", "-"):
                self.assertEqual(
                    self.cli("--no-runtime", "-e", code, "--", value).stdout,
                    self.cli("--compat", "-e", code, "--", value).stdout,
                )

    def test_borrowed_matches(self):
        template = r"""
local s=arg[1] or "abc=42"
local k,v=SUBJECT:match("^(%a+)=(%d+)$")
print(k,v,type(k))
if k then
    local inner=v:match("(%d+)")
    local noise=s:reverse()
    print(noise,inner,#k,tonumber(v,10),v:byte(-1))
end
print(k or "a\0b",tostring(v))
"""
        for expr, extra in [("s", 0), ("s:upper()", 1)]:
            code = template.replace("SUBJECT", expr)
            for value, success in [
                ("abc=123", 1),
                ("", 0),
                ("a=1!", 0),
                ("x=" + "9" * 1234, 1),
            ]:
                with self.subTest(expr=expr, length=len(value)):
                    actual = self.cli(
                        "--profile", "--no-runtime", "-e", code, "--", value
                    )
                    self.assertEqual(
                        actual.stdout,
                        self.cli("--compat", "-e", code, "--", value).stdout,
                    )
                    usage = json.loads(actual.stderr)["buffers"]
                    self.assertEqual(usage["allocated"], extra + success)
                    self.assertEqual(usage["live_bytes"], 0)

    def test_substitution(self):
        source = ROOT / "tests/proofs/substitution.lua"
        facts = json.loads(self.cli("--report-json", source).stdout)
        self.assertEqual(facts["mode"], "direct")
        self.assertTrue(all(x["substitutions"] == 8 for x in facts["paths"]))
        for value in ("", "aa=9       x=85", "b=12" * 75, "plain"):
            for limit in ("0", "2", "-1", "5000"):
                actual = self.cli(
                    "run", "--profile", "--no-runtime", source, "--", value, limit
                )
                self.assertEqual(
                    actual.stdout,
                    subprocess.check_output([REF, source, value, limit], text=True),
                )
                usage = json.loads(actual.stderr)["buffers"]
                self.assertEqual(usage["allocated"], usage["released"])
        code = 'local s=arg[1] or "ab";local x,n=s:gsub("(%a+)","[%1]");print(n,#x)'
        probe = self.cli("--no-runtime", "--profile", "-e", code, "--", "a b c")
        self.assertEqual(probe.stdout, "3\t11\n")
        self.assertEqual(json.loads(probe.stderr)["buffers"]["allocated"], 0)
        for args in (
            '"%w+","%2"',
            '"%a*","x"',
            '"%b()", "x"',
            '"%w+",function(s)return s end',
            '"%a+",{x="a"}',
        ):
            code = 'local s=arg[1] or "abc";print(s:gsub(' + args + "))"
            self.assertNotEqual(
                json.loads(self.cli("--report-json", "-e", code).stdout)["mode"],
                "direct",
            )

    def test_scan_allocations(self):
        src = ROOT / "tools/workloads/words.lua"
        report = json.loads(self.cli("--report-json", src).stdout)
        self.assertEqual(report["paths"][0]["byte_patterns"], 1)
        result = self.cli("run", "--profile", "--no-runtime", src)
        self.assertEqual(result.stdout.split()[0], "240000")
        self.assertEqual(
            result.stdout,
            subprocess.check_output([REF, src], text=True, timeout=15),
        )
        stats = json.loads(result.stderr)["buffers"]
        self.assertEqual(stats["allocated"], 1)
        self.assertEqual(stats["live_bytes"], 0)

    def test_streamed_output(self):
        src = """local x=math.tointeger(arg[1]) or 20
        local y=arg[2] or "hello"
        for i=1,x do
            print(("value %+4d %s %g"):format(i,y,i*1.1))
            print(y .. i .. " / " .. (i*0.5))
        end"""
        args = ["--", "130", "bbb"]
        result = self.cli("--profile", "--no-runtime", "-e", src, *args)
        self.assertEqual(result.stdout, self.cli("--compat", "-e", src, *args).stdout)
        self.assertEqual(json.loads(result.stderr)["buffers"]["allocated"], 0)
        plan = json.loads(self.cli("--report-json", "-e", src).stdout)
        self.assertGreater(plan["paths"][0]["streamed_strings"], 0)
        shared = """local s=(arg[1] or "a"):upper()
        local line=s.."!"..s
        if #s==1 then print("one "..line) else print("long "..line) end
        print(line..line, s..line..s, #line)"""
        for value in ["a", "result"]:
            result = self.cli("--profile", "--no-runtime", "-e", shared, "--", value)
            self.assertEqual(
                result.stdout, self.cli("--compat", "-e", shared, "--", value).stdout
            )
            stats = json.loads(result.stderr)["buffers"]
            self.assertEqual(stats["live_bytes"], 0)
            self.assertGreater(stats["allocated"], 0)

    def test_rejected_formats(self):
        for fmt in ("%", "%ld", "%0.3c", "%#s", "%12q", "%0999d", "%*s", "%n"):
            code = f'local x=math.tointeger(arg[1]) or 1;print((pcall(string.format,"{fmt}",x)))'
            result = self.cli("-e", code, "--", "2")
            self.assertEqual(result.stdout, "false\n")
            self.assertFalse(
                json.loads(self.cli("--report-json", "-e", code).stdout)["mode"]
                == "direct"
            )

    def test_buffer_output(self):
        src = ROOT / "tests/proofs/output.lua"
        for size in ("0", "1", "18.5", "512"):
            result = self.cli("run", "--no-runtime", "--profile", src, "--", size, "λ")
            self.assertEqual(
                result.stdout, self.cli("run", "--compat", src, "--", size, "λ").stdout
            )
            buf = json.loads(result.stderr)["buffers"]
            self.assertEqual(buf["allocated"], buf["released"])
            self.assertEqual(buf["live_bytes"], 0)
            self.assertLessEqual(buf["allocated"], 4 + 2 * (float(size) > 0))
        for expr in (
            "print(io.write('hello')==io.stdout)",
            "print(io.flush())",
            "local t={x=1,y=2}; for k in pairs(t) do print(k) end",
            "local t={[2]=2,[1]=1}; print(next(t))",
        ):
            data = json.loads(self.cli("--report-json", "-e", expr).stdout)
            self.assertNotEqual(data["mode"], "direct")
        self.assertEqual(
            self.cli("-e", "print(io.write('hello')==io.stdout)").stdout, "hellotrue\n"
        )

    def test_recursion_limits(self):
        src = """local function sum(n)
            if n<1 then return 0 end
            return n+sum(n-1)
        end
        print(sum(math.tointeger(arg[1]) or 20))"""
        for n, mode in [
            (25, "direct"),
            (512, "direct"),
            (513, "runtime"),
            (2000, "runtime"),
        ]:
            r = self.cli("--profile", "-e", src, "--", str(n))
            self.assertEqual(r.stdout, str(n * (n + 1) // 2) + "\n")
            self.assertEqual(json.loads(r.stderr)["mode"], mode)

    def test_storage_lifetimes(self):
        program = """local text=arg[1] or "data"
        local count=math.tointeger(arg[2]) or 10000
        local n=0
        for i=1,count do
            local y=("["..text.."]"):upper():sub(2,-2)
            n=n+#y
        end
        print(n)
        """
        result = self.cli(
            "--profile", "--no-runtime", "-e", program, "--", "abc", "10000"
        )
        self.assertEqual(result.stdout, "30000\n")
        self.assertEqual(json.loads(result.stderr)["buffers"]["allocated"], 0)
        for f in ("dynamic_arrays", "text"):
            result = self.cli(
                "run",
                "--no-runtime",
                "--profile",
                ROOT / "tests/proofs" / (f + ".lua"),
                "--",
                "21",
                "foo",
                "4",
            )
            stats = json.loads(result.stderr)["buffers"]
            self.assertGreater(stats["allocated"], 0)
            self.assertEqual(stats["allocated"], stats["released"])
            self.assertEqual(stats["live_bytes"], 0)
            if f == "dynamic_arrays":
                self.assertEqual(stats["peak_bytes"], 2 * 21 * 8)
        program = program.replace("n=n+#y", "for i=1,#y do n=n+y:byte(i) end")
        result = self.cli(
            "--profile", "--no-runtime", "-e", program, "--", "abc", "500"
        )
        self.assertEqual(result.stdout, "99000\n")
        stats = json.loads(result.stderr)["buffers"]
        self.assertEqual(stats["allocated"], stats["released"])
        self.assertEqual(stats["live_bytes"], 0)
        self.assertLess(stats["peak_bytes"], 64)

    def test_library_reachability(self):
        for name in ("fields", "library_escape"):
            path = ROOT / "tests/mixed" / (name + ".lua")
            report = json.loads(self.cli("--report-json", path).stdout)
            self.assertEqual(report["mode"], "selected")
            self.assertFalse(report["interpreter"])
            self.assertEqual(
                self.cli("run", path).stdout, self.cli("run", "--compat", path).stdout
            )
        for code, loader, output in [
            ('print(collectgarbage("count")>0)', False, "true"),
            (
                'local a=getmetatable("x").__index; print(a[arg[1] or "upper"]("test"))',
                False,
                "TEST",
            ),
            ('local f=arg[1] or "upper"; print(("test")[f]("test"))', False, "TEST"),
            ('local env=_ENV; print(env["lo".."ad"]("return 42")())', True, "42"),
            ('print(debug.getregistry()[2].load("return 42")())', True, "42"),
            ('collectgarbage("collect"); print(load("return 42")())', True, "42"),
        ]:
            with self.subTest(code=code):
                data = json.loads(self.cli("--report-json", "-e", code).stdout)
                self.assertEqual(data["interpreter"], loader)
                self.assertEqual(self.cli("-e", code).stdout, output + "\n")
        exe = self.work / "scan"
        data = json.loads(
            self.cli("--stats", ROOT / "tools/workloads/bytes.lua", "-o", exe).stderr
        )
        full = json.loads(
            self.cli(
                "--stats", "--compat", ROOT / "tools/workloads/bytes.lua", "-o", exe
            ).stderr
        )
        self.assertLess(data["code_bytes"], full["code_bytes"])
        self.assertLess(data["compiled_functions"], full["compiled_functions"])

    def test_file_size_report(self):
        src = ROOT / "tests/fixtures/fib.lua"
        formats = {
            "a64-macos": "__TEXT",
            "a64-linux": "load segment",
            "x64-linux": "load segment",
            "x64-windows": ".text",
            "wasm32-wasi": "Code",
            "wasm64-wasi": "Code",
        }
        for target, mark in formats.items():
            if not available(target):
                continue
            for policy in ("--no-runtime", "--compat"):
                with self.subTest(target=target, policy=policy):
                    args = ("--target=" + target, policy, src)
                    summary = self.cli("--size-report", *args).stdout
                    total = int(re.search(r"(\d+) bytes +Executable", summary)[1])
                    layout = summary.split("On-disk layout\n")[1].split(
                        "Largest function bodies"
                    )[0]
                    self.assertIn(mark, layout)
                    self.assertEqual(
                        total,
                        sum(
                            map(
                                int,
                                re.findall(r"^\s*(\d+) bytes", layout, re.MULTILINE),
                            )
                        ),
                    )
                    image = self.work / "image"
                    record = json.loads(self.cli("--stats", *args, "-o", image).stderr)
                    self.assertEqual(record["file_bytes"], image.stat().st_size)
                    self.assertEqual(total, record["file_bytes"])
                    self.assertEqual(
                        sum(record["code_by_origin"].values()), record["code_bytes"]
                    )
                    largest = [f["bytes"] for f in record["largest_functions"]]
                    self.assertTrue(1 <= len(largest) <= 10)
                    self.assertEqual(largest, sorted(largest, reverse=True))
                    self.assertEqual(
                        record["embedded_chunk_bytes"] == 0, policy == "--no-runtime"
                    )
        report = self.work / "size.txt"
        self.cli("--size-report", "-o", report, "-e", "error('never executed')")
        self.assertIn("Largest function bodies", report.read_text())
        self.assertFalse(any(p.name.startswith(".flua.") for p in self.work.iterdir()))
        bad = self.work / "bad.lua"
        bad.write_text("local n=7")
        proc = subprocess.run(
            [CLI, "--size-report", "-o", bad, bad],
            capture_output=True,
            check=False,
            timeout=10,
        )
        self.assertNotEqual(proc.returncode, 0)
        self.assertEqual(bad.read_text(), "local n=7")

    def test_build_stats(self):
        for target in (
            "a64-macos",
            "wasm32-wasi",
            "wasm64-wasi",
            "a64-linux",
            "x64-linux",
            "x64-windows",
        ):
            if not available(target):
                continue
            with self.subTest(target=target):
                path = self.work / target
                result = self.cli(
                    "--stats",
                    "--target",
                    target,
                    "--no-runtime",
                    ROOT / "tests/fixtures/fib.lua",
                    "-o",
                    path,
                )
                d = json.loads(result.stderr)
                self.assertEqual(result.stdout, "")
                self.assertEqual(d["target"], target)
                self.assertEqual(d["embedded_chunk_bytes"], 0)
                self.assertEqual(d["file_bytes"], path.stat().st_size)
                self.assertGreater(d["code_bytes"], 0)
                self.assertGreater(d["ms"]["total"], 0)
                self.assertFalse(d["interpreter"])
        self.cli("--symbols", ROOT / "tests/fixtures/fib.lua", "-o", "fib")
        self.assertIn(b"lua_proto_1_i64", (self.work / "fib").read_bytes())


if __name__ == "__main__":
    unittest.main(verbosity=2)
