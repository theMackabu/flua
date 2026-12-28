import argparse
import json
import os
import shutil
import statistics
import subprocess
import tempfile
import time
from pathlib import Path

if __package__:
    from .flua_targets import BUILD, ROOT
else:
    from flua_targets import BUILD, ROOT

CASES = ("bitwise", "closure", "coroutine", "events", "pm", "sort", "math", "strings")


def measure(name, lua, rounds):
    with tempfile.TemporaryDirectory(prefix="flua-upstream-bench-") as d:
        work = Path(d)
        for path in (ROOT / "vendor/lua/testes").glob("*.lua"):
            shutil.copyfile(path, work / path.name)
        env = {
            **os.environ,
            "LUA_PATH": "./?.lua;./?/init.lua",
            "LUA_CPATH": "",
            "TMPDIR": d,
            "FTLC_NOCACHE": "1",
        }
        source = name + ".lua"
        exe = work / "test"
        subprocess.run(
            [BUILD / "flua", "-O3", source, "-o", exe],
            cwd=work,
            env=env,
            check=True,
            timeout=60,
        )
        commands = {"flua": [exe], "lua": [lua, source]}
        times = {k: [] for k in commands}
        for i in range(rounds + 2):
            for tag in list(commands) if not i % 2 else list(reversed(commands)):
                start = time.perf_counter_ns()
                result = subprocess.run(
                    commands[tag],
                    cwd=work,
                    env=env,
                    capture_output=True,
                    stdin=subprocess.DEVNULL,
                    check=False,
                    timeout=60,
                )
                elapsed = (time.perf_counter_ns() - start) / 1e6
                last_line = result.stdout.rstrip().rpartition(b"\n")[2]
                if result.returncode or last_line != b"OK":
                    raise RuntimeError(
                        (
                            source,
                            tag,
                            result.returncode,
                            result.stdout[-200:],
                            result.stderr[-300:],
                        )
                    )
                if i >= 2:
                    times[tag].append(elapsed)
        return times


def main():
    parser = argparse.ArgumentParser(
        description=(
            "Measure whole Lua tests with dynamic behavior and their own assertions.\n"
            "\n"
            "Unlike tools/benchmark.py, these scripts can print timings and random "
            "seeds.\n"
            "Every measured execution must exit successfully and reach its final OK.\n"
        )
    )
    parser.add_argument(
        "--reference",
        type=Path,
        default=Path(os.environ.get("FLUA_REFERENCE", BUILD / "lua55")),
    )
    parser.add_argument("--rounds", type=int, default=13)
    parser.add_argument("--json", type=Path)
    opts = parser.parse_args()
    if opts.rounds < 1 or (opts.json and opts.json.exists()):
        parser.error("choose a positive number of rounds and a new output file")
    results = {}
    print("Median milliseconds including launch, two warmups")
    print("test                FLua       Lua    Lua/FLua")
    ratios = []
    for name in CASES:
        t = results[name] = measure(name, opts.reference.resolve(), opts.rounds)
        app, ref = statistics.median(t["flua"]), statistics.median(t["lua"])
        ratios.append(ref / app)
        print(f"{name:16} {app:7.2f}   {ref:7.2f}   {ref / app:7.2f}x", flush=True)
    print(f"Geometric mean {statistics.geometric_mean(ratios):.3f}x")
    if opts.json:
        with opts.json.open("x") as out:
            json.dump(results, out, indent=2)
            out.write("\n")


if __name__ == "__main__":
    main()
