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
INPUT = ROOT / "tests/cmodules"
CALC = ROOT / "tests/fixtures/cmodule"
FLAGS = [
    "--bundle",
    "--c-module",
    f"probe={INPUT / 'probe.c'}",
    "--c-module",
    f"native.calc={CALC / 'calc.c'}",
    "--c-source",
    INPUT / "scale.c",
    "--c-include",
    INPUT / "include",
    "-DSCALE_FACTOR=6",
    "-fdefer-ts",
    INPUT / "main.lua",
]
EXPECTED = b":preload:\t43\t42\ntrue\tpaused\ntrue\t42\n1\t42\n21\t22\n"


class Modules(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="flua C modules ")
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name)

    def run_command(self, *args, error=False):
        p = subprocess.run(
            args,
            cwd=self.work,
            env={**os.environ, "FTLC_VERIFY_IR": "1"},
            capture_output=True,
            check=False,
            timeout=45,
        )
        if error:
            self.assertIn(p.returncode, (1, 2), p)
        else:
            self.assertEqual(p.returncode, 0, p.stderr[:600])
        return p

    def test_registered_openers(self):
        self.run_command(CLI, "check", *FLAGS)
        report = json.loads(self.run_command(CLI, "--report-json", *FLAGS).stdout)
        self.assertEqual(
            [x["opener"] for x in report["c_modules"]],
            ["luaopen_probe", "luaopen_native_calc"],
        )
        self.assertTrue(report["interpreter"])
        self.assertEqual(
            self.run_command(CLI, "run", "--aot-only", *FLAGS).stdout,
            EXPECTED.replace(b"\n1\t42\n", b"\n1\tfalse\n"),
        )
        self.run_command(CLI, "--no-runtime", *FLAGS, error=True)
        self.run_command(CLI, "--emit-bytecode", *FLAGS, error=True)

    def test_cross_api(self):
        targets = {HOST: None}
        if shutil.which("node"):
            targets.update({"wasm32-wasi": None, "wasm64-wasi": None})
        for name, var in (
            ("x64-linux", "FLUA_LINUX_IMAGE"),
            ("a64-linux", "FLUA_ARM_LINUX_IMAGE"),
            ("x64-windows", "FLUA_WINDOWS_RUNNER"),
        ):
            if os.environ.get(var):
                targets[name] = os.environ[var]
        for name, tool in targets.items():
            if not available(name):
                continue
            for opt in ("-O0", "-O3"):
                with self.subTest(target=name, opt=opt):
                    opts = ["--target", name, opt, *FLAGS]
                    if name == "x64-windows":
                        binary = self.work / "app.exe"
                        self.run_command(CLI, *opts, "-o", binary)
                        out = self.run_command(tool, binary)
                    else:
                        if tool:
                            opts += ["--docker-image", tool]
                        out = self.run_command(CLI, "run", *opts)
                    self.assertEqual(out.stdout, EXPECTED)

    def test_without_sources(self):
        d = self.work / "some sources"
        shutil.copytree(CALC, d)
        app = self.work / "app"
        self.run_command(
            CLI,
            "--bundle",
            "--c-module",
            f"native.calc={d / 'calc.c'}",
            d / "main.lua",
            "-o",
            app,
        )
        shutil.rmtree(d)
        self.assertEqual(self.run_command(app).stdout, b":preload:\t42\n8\t6\ntrue\n")

    def test_external_input_diagnostics(self):
        src = self.work / "bad.c"
        main = CALC / "main.lua"
        dst = self.work / "preserve"
        dst.write_text("old")
        src.write_text(
            "#include <lua.h>\nint luaopen_test(lua_State* L){ return missing_value; }\n"
        )
        broken = ["--c-module", f"test={src}"]
        err = self.run_command(CLI, "check", *broken, main, error=True)
        self.assertIn(b"bad.c:2:", err.stderr)
        self.run_command(CLI, *broken, main, "-o", dst, error=True)
        self.assertEqual(dst.read_text(), "old")
        src.write_text("int unrelated(void){return 3;}\n")
        self.assertIn(
            b"luaopen_test",
            self.run_command(CLI, "check", *broken, main, error=True).stderr,
        )
        for extra in [
            ["--c-module", "invalid"],
            ["--c-source", src],
            ["--c-module", f"string={src}"],
            [*broken, "--c-module", f"test={src}"],
            [*broken, "--module", f"test={main}"],
            [*broken, "-D1abc"],
            [*broken, "--c-include", "missing-dir"],
            ["-fdefer-ts"],
        ]:
            self.run_command(CLI, *extra, main, "-o", dst, error=True)
            self.assertEqual(dst.read_text(), "old")
        hdr = self.work / "my_header.h"
        hdr.write_text("#include <lua.h>\n")
        src.write_text(
            '#include "my_header.h"\nint luaopen_test(lua_State* L){return 0;}\n'
        )
        self.run_command(CLI, *broken, main, "-o", hdr, error=True)
        self.assertEqual(hdr.read_text(), "#include <lua.h>\n")


if __name__ == "__main__":
    unittest.main(verbosity=2)
