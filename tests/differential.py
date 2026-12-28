import os
import random
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from flua_targets import BUILD, IMAGE_VARIABLES, ROOT, available
from flua_targets import TARGETS as SUPPORTED

HOST = (BUILD / "host").read_text().strip()
IMAGES = {target: os.environ.get(key) for target, key in IMAGE_VARIABLES.items()}
WINDOWS_RUNNER = os.environ.get("FLUA_WINDOWS_RUNNER")
TARGETS = [HOST]
if shutil.which("node"):
    for target in SUPPORTED:
        if target.endswith("-wasi") and available(target):
            TARGETS.append(target)
for target, image in IMAGES.items():
    if image and target != HOST:
        TARGETS.append(target)
if WINDOWS_RUNNER:
    TARGETS.append("x64-windows")
if os.environ.get("FLUA_TEST_TARGETS"):
    TARGETS = os.environ["FLUA_TEST_TARGETS"].split(",")
verified = []
rng = random.Random(140)
REFERENCE = Path(os.environ.get("FLUA_REFERENCE", BUILD / "lua55")).resolve()


def check(source, label, arguments=(), options=(), data=None):
    with tempfile.TemporaryDirectory() as d:
        path = Path(d) / "test.lua"
        path.write_text(source)
        expected = subprocess.run(
            [REFERENCE, path, *arguments],
            input=data,
            capture_output=True,
            timeout=30,
            check=True,
        ).stdout
        for target in TARGETS:
            for opt in ("-O0", "-O3"):
                driver = BUILD / "flua"
                flags = ["--target=" + target, opt, *options, path]
                args = [driver, "run", *flags, "--", *arguments]
                if target in IMAGES and target != HOST:
                    if not IMAGES[target]:
                        raise ValueError(f"set a Docker image for {target}")
                    args = [
                        driver,
                        "run",
                        "--docker-image",
                        IMAGES[target],
                        *flags,
                        "--",
                        *arguments,
                    ]
                if target == "x64-windows":
                    if not WINDOWS_RUNNER:
                        raise ValueError("set FLUA_WINDOWS_RUNNER")
                    binary = Path(d) / "test.exe"
                    subprocess.run(
                        [driver, *flags, "-o", binary],
                        check=True,
                        timeout=40,
                        env={**os.environ, "FTLC_VERIFY_IR": "1"},
                    )
                    args = [WINDOWS_RUNNER, binary, *arguments]
                r = subprocess.run(
                    args,
                    input=data,
                    capture_output=True,
                    timeout=30,
                    env={**os.environ, "FTLC_VERIFY_IR": "1"},
                    check=False,
                )
                if r.returncode or r.stdout != expected:
                    pairs = zip(r.stdout.splitlines(), expected.splitlines())
                    mismatch = next(
                        ((k, a, b) for k, (a, b) in enumerate(pairs, 1) if a != b), None
                    )
                    raise AssertionError(
                        (
                            label,
                            target,
                            opt,
                            r.returncode,
                            r.stderr[:500],
                            mismatch,
                            len(r.stdout),
                            len(expected),
                        )
                    )
    lines = len(expected.splitlines())
    verified.append(lines)
    print(f"{label}: {lines} output lines matched Lua 5.5.1 on each target and level")


def arithmetic():
    yield "local function f(a,b)"
    yield "  return (a+b)*3-(b-a)*2"
    yield "end"
    yield "local function dyn(t) return f(t[1], t[2]) end"
    for _ in range(110):
        a = rng.randrange(-50000, 50000)
        b = rng.choice([1, -1]) * rng.randint(1, 150)
        yield f"print(f({a},{b}),dyn({{{a},{b}}}), {a} // {b}, {a} % {b}, ({a}) < ({b}), {a} + 0.125)"
    for _ in range(50):
        a = rng.randrange(-30000, 30000) / 4
        b = rng.choice([0.25, 2.5, -3.125, -0.75])
        yield f"print(f({a},{b}), f({a},1), dyn({{{a},{b}}}), {a} % {b}, {a} // {b})"


def flow():
    yield """local function sum(a,b,step)
    local n,x = 0, 1
    for i=a,b,step do
        if i%2==1 then n=n+i else x=x-i end
        if i == -10 then break end
    end
    return n-x
end
local function branch(x)
    if x < 0 then return nil elseif x < 5 then return false else return x * 3 end
end
"""
    for _ in range(120):
        a, b = rng.randint(-80, 80), rng.randint(-80, 80)
        step = rng.choice([-5, -2, -1, 1, 3, 4])
        yield f"print(sum({a},{b},{step}), branch({a}) or 'none', branch({b}) and {a})"


if __name__ == "__main__":
    print("Comparing -O0 and -O3 for", ", ".join(TARGETS))
    for f in sorted((ROOT / "tests/compat").glob("*.lua")):
        check(f.read_text(), "compat " + f.stem)
        check(f.read_text(), "precompiled loads " + f.stem, options=["--bundle-loads"])
    for f in sorted((ROOT / "tests/mixed").glob("*.lua")):
        check(f.read_text(), "mixed " + f.stem)
        if f.stem == "conditional":
            for args in (["2", "9"], ["2.5", "0"], ["1", "9223372036854775807"]):
                check(f.read_text(), "mixed conditional " + str(args), args)
    for f in sorted((ROOT / "tests/proofs").glob("*.lua")):
        check(f.read_text(), f.stem, options=["--no-runtime"])
        if f.stem == "protected":
            check(
                f.read_text(),
                "memory error bypasses the handler",
                ["not enough memory"],
                options=["--no-runtime"],
            )
        if f.stem in (
            "yieldconcat",
            "chains",
            "collector",
            "collection",
            "root_lifetimes",
            "thread_roots",
            "live_threads",
            "generators",
            "iterators",
            "coroutines",
            "yieldmeta",
            "suspended",
            "protected",
            "effects",
            "metatables",
            "reflection",
            "active_frames",
            "paused_frames",
            "backedges",
            "records",
            "recurrence",
        ):
            check(f.read_text(), f.stem + " forced runtime", options=["--compat"])
        if f.stem in ("presence", "radix"):
            for args in (
                ["", "FF"],
                ["λx", "7f"],
                ["fffffffffffffffe"],
                ["-not-a-number", "abc"],
            ):
                check(
                    f.read_text(),
                    f.stem + " " + str(args),
                    args,
                    options=["--no-runtime"],
                )
        if f.stem == "scans":
            for args in ([""], ["one,two,three,8,λx"]):
                check(
                    f.read_text(),
                    "byte patterns " + args[0],
                    args,
                    options=["--no-runtime"],
                )
        if f.stem == "chains":
            for args in (["abc", "7"], ["lambda", "-3"]):
                check(
                    f.read_text(),
                    "dynamic comparison " + args[1],
                    args,
                    options=["--no-runtime"],
                )
        if f.stem in (
            "field_updates",
            "value_records",
            "loop_calls",
            "field_joins",
            "resume_loop",
            "flags",
            "columns",
        ):
            for args in (["0"], ["55"]):
                check(
                    f.read_text(),
                    f.stem + " " + args[0],
                    args,
                    options=["--no-runtime"],
                )
        if f.stem == "format":
            for args in (
                ["42", "λx", "hi"],
                ["-9223372036854775808", "a" * 140],
                ["0", ""],
            ):
                check(
                    f.read_text(),
                    "formatted output " + args[0],
                    args,
                    options=["--no-runtime"],
                )
        if f.stem in ("iterate", "dynamic_arrays", "output", "generators"):
            for args in (["0"], ["-7"], ["19.75", "λx", ""], ["1200", "long argument"]):
                check(f.read_text(), f"{f.stem} {args}", args, options=["--no-runtime"])
        if f.stem == "text":
            for args in (
                ["", "other", "0"],
                ["xYzλ😊", "ok", "3"],
                ["UPPER", "abc", "-4"],
            ):
                check(f.read_text(), f"{f.stem} {args}", args, options=["--no-runtime"])
        if f.stem == "arguments":
            for args in (["-5.5", "3.0"], ["0x1.fp+3", "3.1"], ["abc", "-0x2"]):
                check(f.read_text(), f"{f.stem} {args}", args, options=["--no-runtime"])
        if f.stem == "argv_loops":
            for args in (
                ["", "11", "-7", "0", " +3.0 "],
                ["12", "1e3", "other", "3.2", "-ff", "λ"],
            ):
                check(
                    f.read_text(),
                    f"argument loop {args}",
                    args,
                    options=["--no-runtime"],
                )
        if f.stem == "inputs":
            for args in ([""], ["alpha", "beta", "gamma delta"]):
                check(f.read_text(), f"{f.stem} with {len(args)} args", args)
        if f.stem == "anchored":
            for value in ("", "xyz=32768", "xyz=34 ", "=", "abc=12=735", "v42"):
                check(
                    f.read_text(),
                    f"anchored {value!r}",
                    [value],
                    options=["--no-runtime"],
                )
        if f.stem in ("bulk_arrays", "append"):
            sizes = ["0", "1", "33", "1590"]
            if f.stem == "bulk_arrays":
                sizes.extend(["2047", "2048", "4099"])
            for value in sizes:
                check(
                    f.read_text(),
                    f"{f.stem} {value}",
                    [value],
                    options=["--no-runtime"],
                )
    for case in ("loops", "branches", "tables"):
        check((ROOT / "tests/fixtures" / (case + ".lua")).read_text(), case)
    check(
        (ROOT / "tests/fixtures/streams/grep.lua").read_text(),
        "plain search with an input pattern",
        [".*"],
        options=["--no-runtime"],
        data=b"1.*\n\nLua\n\x00.*\nlast.*",
    )
    check(
        (ROOT / "tests/fixtures/streams/words.lua").read_text(),
        "standard input and nested matching",
        options=["--no-runtime"],
        data=b"Lua counts LUAgames\n\nlua\x00Lua\nno newline",
    )
    check(
        (ROOT / "tests/fixtures/streams/samples.lua").read_text(),
        "growable array of input samples",
        options=["--no-runtime"],
        data=b"7\n999\n3\n1 2\n \n 42 \n0\n" * 333 + b"42",
    )
    check(
        (ROOT / "tests/fixtures/streams/metrics.lua").read_text(),
        "anchored captures in a reused line buffer",
        options=["--no-runtime"],
        data=b"api=7\nother=54\napi=7x\n\x00=6\n\napi=18446744073709551617\napi=3",
    )
    check(
        'for s in io.stdin:lines("L") do print(#s,s:sub(1,2),s:sub(-2)) end',
        "retained line endings",
        options=["--no-runtime"],
        data=b"\n\x00ab\nhalf\r\n" + b"z" * 14500 + b"\nlast",
    )
    check((ROOT / "tests/fixtures/fib.lua").read_text(), "direct recursion")
    check(
        (ROOT / "tests/fixtures/points.lua").read_text(), "local tables and stack array"
    )
    check(
        (ROOT / "tests/scalars.lua").read_text(),
        "numeric reductions and primitive output",
    )
    check((ROOT / "tests/selected.lua").read_text(), "selected standard libraries")
    check(
        (ROOT / "tests/fixtures/lua55.lua").read_text(),
        "Lua 5.5 features",
        options=["--no-runtime"],
    )
    check(
        (ROOT / "tests/fixtures/lua55.lua").read_text(),
        "Lua 5.5 full runtime",
        options=["--compat"],
    )
    check(
        (ROOT / "tests/fixtures/lua55.lua").read_text(),
        "Lua 5.5 AOT only",
        options=["--aot-only"],
    )
    check(
        (ROOT / "tests/native.lua").read_text(),
        "closures, coroutines, hooks and specialization guards",
    )
    check(
        "--[==[\nprint('ignored ]] comment')\n]==]\n"
        + (ROOT / "tests/semantics.lua").read_text(),
        "semantics",
    )
    check("\n".join(arithmetic()), "specializations and mixed numeric data")
    check("\n".join(flow()), "loops and conditional returns")
    print(
        f"{len(verified)} cases passed, {sum(verified):,} output lines per target and level"
    )
