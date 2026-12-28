import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from flua_targets import BUILD, ROOT, available


class Installation(unittest.TestCase):
    def test_unbuilt_checkout(self):
        with tempfile.TemporaryDirectory(prefix="flua unbuilt ") as tmp:
            root = Path(tmp)
            override = patch.dict(os.environ, FLUA_BUILD_DIR=str(root / "build"))
            override.start()
            self.addCleanup(override.stop)
            (root / "tools").mkdir()
            (root / "src/cli").mkdir(parents=True)
            for name in (
                "flua",
                "meson.build",
                "src/cli/help.txt",
                "tools/targets.txt",
            ):
                shutil.copy2(ROOT / name, root / name)
            cli = root / "flua"
            self.assertIn(
                b"--list-targets", subprocess.check_output([cli, "--help"], timeout=10)
            )
            listing = subprocess.check_output([cli, "--list-targets"], timeout=10)
            self.assertIn(b"build with Meson", listing)
            result = subprocess.run(
                [cli, "--version"], capture_output=True, check=False, timeout=10
            )
            self.assertEqual(result.returncode, 2)
            self.assertEqual(result.stdout, b"")
            self.assertIn(b"meson setup", result.stderr)

    def test_standalone(self):
        with tempfile.TemporaryDirectory(prefix="flua standalone ") as tmp:
            root = Path(tmp)
            cli = root / "renamed compiler"
            shutil.copy2(BUILD / "flua", cli)
            env = {"PATH": "", "TMPDIR": tmp}
            host = (BUILD / "host").read_text().strip()

            def run(*args):
                return subprocess.check_output(
                    [cli, *args], cwd=tmp, env=env, timeout=30
                )

            self.assertIn(host.encode(), run("--version"))
            targets = dict(
                line.split("\t") for line in run("--list-targets").decode().splitlines()
            )
            self.assertEqual(
                [t for t, state in targets.items() if state == "installed"], [host]
            )
            self.assertEqual(run("-e", "print(6*7)"), b"42\n")
            self.assertEqual(
                run("-e", "print(arg[1],arg[2])", "--", "a b", "$*"), b"a b\t$*\n"
            )
            src = ROOT / "tests/fixtures/cmodule"
            self.assertEqual(
                run("run", "--c-module", f"native.calc={src}/calc.c", src / "main.lua"),
                b":preload:\t42\n8\t6\ntrue\n",
            )
            profile = subprocess.run(
                [
                    cli,
                    "run",
                    "--profile",
                    ROOT / "tools/workloads/closure.lua",
                    "--",
                    "12",
                ],
                capture_output=True,
                check=True,
                cwd=tmp,
                env=env,
                timeout=30,
            )
            trace = root / "run.jsonl"
            trace.write_bytes(profile.stderr)
            source = ROOT / "tools/workloads/closure.lua"
            self.assertIn(b"closure.lua:8", run("--profile-report", trace, source))
            self.assertEqual(
                run("run", "--profile-use", trace, source, "--", "12"), profile.stdout
            )
            trace.unlink()
            self.assertIn(b"YaoYuan", run("--licenses"))
            self.assertEqual(list(root.iterdir()), [cli])

            if available("wasm32-wasi"):
                wasm = "flua-wasm32-wasi"
                shutil.copy2(BUILD / wasm, root / wasm)
                self.assertIn(b"wasm32-wasi\tinstalled", run("--list-targets"))
                run("build", "--target=wasm32-wasi", "-e", "print(42)")
                self.assertEqual((root / "a.wasm").read_bytes()[:4], b"\x00asm")

    def test_disabled_backend(self):
        with tempfile.TemporaryDirectory(prefix="flua stale ") as tmp:
            root = Path(tmp)
            cli = root / "flua"
            shutil.copy2(BUILD / "flua", cli)
            (root / "meson-private").mkdir()
            (root / "meson-private/coredata.dat").touch()
            host = (BUILD / "host").read_text().strip()
            (root / "targets").write_text(host + "\n")
            (root / "flua-wasm32-wasi").write_text("#!/bin/sh\nexit 123\n")
            (root / "flua-wasm32-wasi").chmod(0o755)
            result = subprocess.run(
                [cli, "--version", "--target", "wasm32-wasi"],
                check=False,
                capture_output=True,
                timeout=10,
            )
            self.assertEqual(result.returncode, 2)
            self.assertIn(f"-Dtargets={host},wasm32-wasi".encode(), result.stderr)

    def test_meson_install(self):
        with tempfile.TemporaryDirectory(prefix="flua prefix ") as tmp:
            stage = Path(tmp) / "stage"
            subprocess.run(
                [
                    "meson",
                    "install",
                    "-C",
                    BUILD,
                    "--no-rebuild",
                    "--quiet",
                    "--destdir",
                    stage,
                ],
                check=True,
                timeout=60,
            )
            moved = stage.rename(Path(tmp) / "moved")
            (cli,) = moved.glob("**/bin/flua")
            self.assertFalse(cli.is_symlink())
            output = subprocess.check_output(
                [cli, "--target=native", "-e", "print(42)"],
                cwd=moved,
                timeout=30,
            )
            self.assertEqual(output, b"42\n")
            listing = subprocess.check_output([cli, "--list-targets"], text=True)
            installed = {
                line.split()[0]
                for line in listing.splitlines()
                if line.endswith("\tinstalled")
            }
            self.assertEqual(installed, set((BUILD / "targets").read_text().split()))
            self.assertFalse(any(moved.rglob("flua-internal")))

    def test_relocation(self):
        with tempfile.TemporaryDirectory(prefix="flua package ") as temp:
            work = Path(temp)
            dest = work / "kit"
            wasm = available("wasm32-wasi")
            command = [
                sys.executable,
                ROOT / "tools/package.py",
                "--skip-build",
            ]
            if wasm:
                command.append("--target=wasm32-wasi")
            command.append(dest)
            subprocess.run(command, check=True, capture_output=True, timeout=60)
            sentinel = dest / "keep"
            sentinel.write_text("untouched")
            failed = subprocess.run(
                command, check=False, capture_output=True, timeout=60
            )
            self.assertEqual(failed.returncode, 2)
            self.assertEqual(sentinel.read_text(), "untouched")
            moved = work / "moved kit"
            dest.rename(moved)
            share = moved / "share/flua"
            cli = moved / "bin/flua"
            self.assertTrue(cli.resolve().is_relative_to(moved.resolve()))
            manifest = json.loads((share / "manifest.json").read_text())
            listing = subprocess.check_output([cli, "--list-targets"], text=True)
            targets = dict(line.split("\t") for line in listing.splitlines())
            self.assertEqual(
                set(manifest["targets"]),
                {t for t, state in targets.items() if state == "installed"},
            )
            self.assertEqual(
                list(targets),
                [
                    line.split("\t")[0]
                    for line in subprocess.check_output(
                        [ROOT / "flua", "--list-targets"], text=True
                    ).splitlines()
                ],
            )
            self.assertNotIn("compiler_revisions", manifest)
            self.assertEqual(manifest["ftlc"], (BUILD / "revision").read_text().strip())
            for target in manifest["targets"]:
                version = subprocess.check_output(
                    [cli, "--version", "--target", target],
                    cwd=work,
                    timeout=10,
                    text=True,
                )
                self.assertIn(f"FTLC {manifest['ftlc']})", version)
            self.assertFalse((share / "examples").exists())
            fixtures = ROOT / "tests/fixtures"
            for flags, result in [
                (
                    ["--bundle-loads", "--no-runtime", fixtures / "loads/main.lua"],
                    b"40\t42\t42\n",
                ),
                (
                    [
                        "--c-module",
                        f"native.calc={fixtures}/cmodule/calc.c",
                        fixtures / "cmodule/main.lua",
                    ],
                    b":preload:\t42\n8\t6\ntrue\n",
                ),
            ]:
                self.assertEqual(
                    subprocess.check_output([cli, "run", *flags], cwd=work, timeout=45),
                    result,
                )
            src = fixtures / "points.lua"
            run = subprocess.run(
                [cli, "run", "--profile", src],
                cwd=work,
                capture_output=True,
                check=True,
                timeout=30,
            )
            log = work / "profile"
            log.write_bytes(run.stderr)
            report = subprocess.check_output(
                [cli, "--profile-report", log, src], cwd=work, timeout=30
            )
            self.assertIn(b"Direct 1", report)
            if wasm and shutil.which("node"):
                self.assertEqual(
                    subprocess.check_output(
                        [cli, "run", "--target=wasm32-wasi", src], cwd=work, timeout=30
                    ),
                    run.stdout,
                )
            missing = next(x for x in targets if x not in manifest["targets"])
            result = subprocess.run(
                [cli, "--target", missing, src],
                cwd=work,
                capture_output=True,
                check=False,
                timeout=30,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(b"does not include", result.stderr)
