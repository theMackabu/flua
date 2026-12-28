import os
import statistics
import subprocess
import tempfile
import time
from pathlib import Path

if __package__:
    from .flua_targets import BUILD, ROOT
else:
    from flua_targets import BUILD, ROOT

env = {**os.environ, "FTLC_NOCACHE": "1"}
expected = b"102334155\n"


def timed(cmd, output=None):
    start = time.perf_counter()
    run = subprocess.run(cmd, env=env, capture_output=True, timeout=20, check=True)
    elapsed = 1000 * (time.perf_counter() - start)
    if output is not None and run.stdout != output:
        raise AssertionError((cmd, run.stdout, run.stderr))
    return elapsed


def main():
    ftlc = (BUILD / "ftlc-seed").read_text().strip()
    with tempfile.TemporaryDirectory() as d:
        print(
            subprocess.check_output(
                [ftlc, "--version"], text=True, env=env
            ).splitlines()[0]
        )
        names = ["FLua", "FTLC C"]
        binaries = [Path(d) / "lua-fib", Path(d) / "c-fib"]
        drivers = [
            [BUILD / "flua", "-O3", ROOT / "tests/fixtures/fib.lua"],
            [ftlc, "-O3", "-fwrapv", ROOT / "tools/workloads/fib.c"],
        ]
        compile_times = [[], []]
        run_times = [[], []]
        trials = 12
        for i in range(trials + 1):
            for j in [i % 2, 1 - i % 2]:
                ms = timed([*drivers[j], "-o", binaries[j]])
                if i:
                    compile_times[j].append(ms)
        for i in range(trials + 1):
            for j in [i % 2, 1 - i % 2]:
                ms = timed([binaries[j]], expected)
                if i:
                    run_times[j].append(ms)
        print(f"fib(40) = 102334155, {trials} alternating runs, 1 warmup, median ms")
        for name, builds, runs, binary in zip(
            names, compile_times, run_times, binaries
        ):
            print(
                f"{name:7s}  compile {statistics.median(builds):7.2f}  run {statistics.median(runs):7.2f}  {binary.stat().st_size:,} bytes"
            )


if __name__ == "__main__":
    main()
