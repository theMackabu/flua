import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from flua_targets import BUILD, IMAGE_VARIABLES, PLATFORMS, ROOT, TARGETS, driver_path

HOST = (BUILD / "host").read_text().strip()
UPSTREAM = ROOT / "vendor/lua/testes"
EXCLUDE = {"all", "api", "memerr", "code", "main", "heavy", "tracegc", "bwcoercion"}


INTERNAL = {
    "api": b"testing C API",
    "memerr": b"testing memory-allocation errors",
    "code": b"testing code generation",
}


def prepare(work, name, internal=False, soft=False):
    for source in UPSTREAM.glob("*.lua"):
        shutil.copy2(source, work / source.name)
    (work / "libs" / "P1").mkdir(parents=True)
    src = work / (name + ".lua")
    flags = []
    if name in ("all", "native-all"):
        src = work / "all.lua"
        prelude = (
            "rawset(_G,'_port',true); rawset(_G,'_soft',"
            + ("true" if soft else "false")
            + ")"
            if internal
            else "_U = true"
        )
        src.write_text(prelude + "\n" + src.read_text().split("\n", 1)[1])
        if name == "native-all":
            flags = [
                "--profile",
                "--module=tracegc=tracegc.lua",
                "--module=bwcoercion=bwcoercion.lua",
            ]
            for path in sorted(work.glob("*.lua")):
                if path.stem in {"all", "heavy", "tracegc", "bwcoercion"}:
                    continue
                flags.append(f"--embed-file={path.name}={path.name}")
    elif name in {"attrib", "files"} or (name in INTERNAL and soft):
        mode = "true" if soft or not internal else "false"
        src.write_text(
            "rawset(_G,'_port',true); rawset(_G,'_soft',"
            + mode
            + "); "
            + src.read_text()
        )
    elif name == "big":
        flags = ["--module=big=big.lua"]
        src = work / "run-big.lua"
        src.write_text("""local worker = coroutine.wrap(package.preload.big)
assert(worker() == 'b')
assert(worker() == 'a')
""")
    return flags, src


def execute(opts, name):
    with tempfile.TemporaryDirectory(prefix="flua-test-") as tmp:
        work = Path(tmp)
        flags, src = prepare(work, name, opts.internal, opts.soft)
        exe = work / ("test.exe" if opts.target == "x64-windows" else "test-exe")
        env = {
            **os.environ,
            "FTLC_VERIFY_IR": "1",
            "TMPDIR": tmp,
            "LUA_PATH": "./?.lua;./?/init.lua",
            "LUA_CPATH": "",
        }
        variant = "flua-internal" if opts.internal else "flua"
        driver = driver_path(opts.target, BUILD, variant)
        args = [driver, "-" + opts.opt, src.name, *flags]
        build = [*args, "-o", exe]
        if name == "native-all":
            report = [
                driver,
                src.name,
                "--report-json",
                *(f for f in flags if f != "--profile"),
            ]
            plan = json.loads(
                subprocess.check_output(report, cwd=work, env=env, timeout=60)
            )
        run = [exe]
        if opts.target.endswith("-wasi"):
            (work / "tmp").mkdir()
            run = [
                ROOT / "runtime/run-wasi",
                "--dir",
                work,
                "--env",
                "LUA_PATH=" + env["LUA_PATH"],
                "--env",
                "LUA_CPATH=",
                exe,
            ]
        elif opts.target == "x64-windows":
            run = [opts.windows_runner, exe]
        elif opts.use_docker:
            run = [
                "docker",
                "run",
                "--rm",
                "--pull=never",
                "--network=none",
                "--platform=" + PLATFORMS[opts.target],
                "--memory=1g",
                "--read-only",
                "--tmpfs",
                "/tmp:rw,size=256m",
                "-w",
                "/work",
                "--mount",
                f"type=bind,source={work},target=/work",
                "-e",
                "LUA_PATH=./?.lua;./?/init.lua",
                "-e",
                "LUA_CPATH=",
                "--entrypoint=/work/test-exe",
                opts.image,
            ]
        for command in (build, run):
            r = subprocess.run(
                command,
                cwd=work,
                env=env,
                stdin=subprocess.DEVNULL,
                capture_output=True,
                timeout=120,
                check=False,
            )
            if r.returncode:
                diagnostics = r.stderr.split(b'{"event":"flua-profile"')[0]
                print((r.stdout[-800:] + diagnostics[-1500:]).decode(errors="replace"))
                return False
        if opts.internal:
            for script, marker in INTERNAL.items():
                if name in ("all", "native-all", script) and marker not in r.stdout:
                    print("internal test skipped:", script)
                    return False
        if name in ("all", "native-all") and b"final OK !!!" not in r.stdout:
            print(r.stdout[-500:])
            return False
        if name == "native-all":
            at = r.stderr.rfind(b'{"event":"flua-profile"')
            if at < 0:
                print("missing native execution profile")
                return False
            data = json.loads(r.stderr[at:].splitlines()[0])
            entered = {e["id"] for e in data["functions"] if e["entries"] > 0}
            required = [
                u
                for u in plan["modules"]
                if u["name"] != "big.lua" or (opts.internal and not opts.soft)
            ]
            missing = [u["source"] for u in required if u["base"] not in entered]
            if missing:
                print("missing native file entries:", missing)
                return False
            print(
                f"  {len(required)} native file entries, {len(entered)} native prototypes executed, "
                f"{data['interpreter_transfers']} transfers into runtime-loaded code"
            )
        return True


def main():
    parser = argparse.ArgumentParser(
        description=(
            "Run the pinned Lua tests against FLua. Each test has a fresh scratch "
            "directory.\n"
            "\n"
            "Use --target x64-linux --all for the upstream portable user suite in a "
            "local\n"
            "Docker image. Only the outer test harness is AOT in that run. Standalone\n"
            "runs compile each supported test file as the entry chunk.\n"
            "--native-all embeds the tests in one executable and checks the profile\n"
            "for native entries after the upstream dump/load round trip.\n"
            "--internal uses a separate assertion-enabled compiler with Lua's own\n"
            "T library. Enable it with -Dinternal=true in the Meson build.\n"
            "WASI runs use Node and a private preopened directory. For Windows, set\n"
            "FLUA_WINDOWS_RUNNER to a Wine executable or a wrapper that runs the\n"
            "program with the test directory as its current working directory.\n"
        )
    )
    parser.add_argument("--target", choices=TARGETS, default=HOST)
    parser.add_argument("--image", help="local Docker image for the Linux target")
    parser.add_argument("--opt", choices=["O0", "Os", "O3"], default="O3")
    parser.add_argument(
        "--internal",
        action="store_true",
        help="enable Lua checkmemory, assertions, API and allocator tests",
    )
    parser.add_argument(
        "--soft",
        action="store_true",
        help="use the lighter internal API and combined suite",
    )
    parser.add_argument(
        "--all",
        action="store_true",
        help="also compile and run all.lua in portable user-test mode",
    )
    parser.add_argument(
        "--native-all",
        action="store_true",
        help="run all.lua with every test script precompiled and verify actual entries",
    )
    parser.add_argument("scripts", nargs="*")
    opts = parser.parse_args()
    if opts.target == "a64-macos" and HOST != "a64-macos":
        parser.error("macOS tests require an Apple silicon host")
    if opts.target.endswith("-wasi") and not shutil.which("node"):
        parser.error("WASI tests require Node")
    if opts.target == "x64-windows":
        runner = os.environ.get("FLUA_WINDOWS_RUNNER", "")
        program = shutil.which(runner)
        if not program:
            parser.error(
                "set FLUA_WINDOWS_RUNNER to Wine or an executable Windows test wrapper"
            )
        opts.windows_runner = Path(program).resolve()
    opts.use_docker = opts.target.endswith("-linux") and (
        opts.target != HOST or bool(opts.image)
    )
    if opts.use_docker and not opts.image:
        opts.image = (
            os.environ.get(IMAGE_VARIABLES[opts.target])
            or f"ant-{opts.target.split('-')[0]}-tc"
        )
    variant = "flua-internal" if opts.internal else "flua"
    configured = json.loads((BUILD / "meson-info/intro-targets.json").read_text())
    binary = driver_path(opts.target, BUILD, variant)
    if not binary.is_file() or not any(t["name"] == binary.name for t in configured):
        option = " with -Dinternal=true" if opts.internal else ""
        parser.error(f"build {opts.target}{option} first")
    available = {p.stem for p in UPSTREAM.glob("*.lua")} - EXCLUDE
    if opts.internal:
        available.update(INTERNAL)
    if not opts.target.endswith("-linux"):
        available.discard("files")
        if opts.all or opts.native_all:
            parser.error(
                "the upstream all.lua user mode needs /dev/full. Use --target x64-linux --all"
            )
    names = opts.scripts or (
        [] if opts.native_all and not opts.all else sorted(available)
    )
    unknown = set(names) - available
    if unknown:
        parser.error("unsupported standalone test(s): " + ", ".join(sorted(unknown)))
    if opts.all:
        names.append("all")
    if opts.native_all:
        names.append("native-all")
    failed = []
    for name in names:
        start = time.monotonic()
        try:
            passed = execute(opts, name)
        except subprocess.TimeoutExpired:
            passed = False
        print(
            f"{name:<15} {'PASS' if passed else 'FAIL'}  {time.monotonic() - start:.2f} s",
            flush=True,
        )
        if not passed:
            failed.append(name)
    label = " (internal)" if opts.internal else ""
    print(
        f"{len(names) - len(failed)}/{len(names)} passed on {opts.target} -{opts.opt}{label}"
    )
    if failed:
        raise SystemExit("failed: " + ", ".join(failed))


if __name__ == "__main__":
    main()
