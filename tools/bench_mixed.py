import argparse
import statistics
import subprocess
import tempfile
import time
from pathlib import Path

if __package__:
    from .flua_targets import BUILD, ROOT
else:
    from flua_targets import BUILD, ROOT

SRC = ROOT / "tools/mixed.lua"


def main():
    parser = argparse.ArgumentParser(
        description=(
            "Time a mixed Lua program against an optional second FLua compiler."
        )
    )
    parser.add_argument(
        "--compare", type=Path, help="FLua compiler for the baseline build"
    )
    parser.add_argument("--rounds", type=int, default=13)
    parser.add_argument("--iterations", type=int, default=600000)
    options = parser.parse_args()
    if min(options.rounds, options.iterations) < 1:
        parser.error("iterations and rounds must be positive")
    drivers = [BUILD / "flua"]
    if options.compare:
        drivers.insert(0, options.compare.resolve())
    with tempfile.TemporaryDirectory() as tmp:
        binaries = []
        for i, driver in enumerate(drivers):
            binary = Path(tmp) / f"bin{i}"
            subprocess.run([driver, "-O3", SRC, "-o", binary], check=True, timeout=60)
            binaries.append(binary)
            print(f"{driver} built {binary.stat().st_size:,} bytes", flush=True)
        print(
            f"Median launch time in ms over {options.rounds} alternating rounds after one warmup"
        )
        for case in ("kernel", "add", "dot", "affine", "pair"):
            args = [case, str(options.iterations)]
            expected = subprocess.check_output(
                [BUILD / "lua55", SRC, *args], timeout=60
            )
            times = [[] for _ in binaries]
            for n in range(options.rounds + 1):
                order = list(range(len(binaries)))
                if n % 2:
                    order.reverse()
                for idx in order:
                    start = time.perf_counter()
                    result = subprocess.check_output([binaries[idx], *args], timeout=60)
                    elapsed = (time.perf_counter() - start) * 1000
                    if result != expected:
                        raise AssertionError((case, binaries[idx], expected, result))
                    if n:
                        times[idx].append(elapsed)
            medians = [statistics.median(values) for values in times]
            delta = f"{medians[0] / medians[1]:6.2f}x" if options.compare else ""
            print(f"{case:8s}", *(f"{ms:8.3f}" for ms in medians), delta, flush=True)


if __name__ == "__main__":
    main()
