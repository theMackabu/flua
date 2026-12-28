#!/usr/bin/env python3
import argparse
import json
import os
import platform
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

DRIVER = BUILD / "flua"
INPUTS = {
    "generator": ["400000"],
    "resume": ["400000"],
    "sieve": ["500000"],
    "sort": ["50000"],
    "particles": ["60000"],
}
CASES = {
    path.stem: (path, INPUTS.get(path.stem, []))
    for path in sorted((ROOT / "tools/workloads").glob("*.lua"))
}
CASES["profiled"] = (
    ROOT / "tools/workloads/feedback.lua",
    ["2000000", "2", "2.5", "7.0"],
)
CASES["promoted"] = (
    ROOT / "tools/workloads/feedback.lua",
    ["2000000", "0.125", "2", "7.0"],
)
for variant in ("kernel", "add", "affine", "dot", "pair"):
    CASES[variant] = (ROOT / "tools/mixed.lua", [variant, "600000"])


def run(command, expected=None):
    start = time.perf_counter_ns()
    result = subprocess.run(
        command, capture_output=True, check=False, timeout=60, env=ENV
    )
    elapsed = (time.perf_counter_ns() - start) / 1e6
    if result.returncode or (expected is not None and result.stdout != expected):
        raise RuntimeError(
            f"failed {command}, exit {result.returncode}, stdout {result.stdout[:250]!r}, "
            f"stderr {result.stderr[:500]!r}, expected {expected!r}"
        )
    return elapsed, result


def interleave(commands, rounds, warmups=1, expected=None):
    names = list(commands)
    times = {name: [] for name in names}
    for i in range(warmups + rounds):
        offset = i % len(names)
        order = names[offset:] + names[:offset]
        if (i // len(names)) % 2 and len(names) > 2:
            order.reverse()
        for name in order:
            elapsed, _ = run(commands[name], expected)
            if i >= warmups:
                times[name].append(elapsed)
    return times


def summary(data):
    return {
        "median_ms": statistics.median(data),
        "min_ms": min(data),
        "max_ms": max(data),
        "samples_ms": data,
    }


def measure(name, opts):
    src, args = CASES[name]
    baseline = [opts.reference, src, *args]
    expected = run(baseline)[1].stdout
    with tempfile.TemporaryDirectory(prefix="flua-bench-") as tmp:
        work = Path(tmp)
        builds = {}
        if opts.compare:
            builds["before"] = [opts.compare, "-" + opts.opt, src]
        builds["flua"] = [DRIVER, "-" + opts.opt, src]
        report = json.loads(run([DRIVER, "--report-json", src])[1].stdout)
        trace = run(
            [DRIVER, "run", "-" + opts.opt, "--profile", src, "--", *args], expected
        )[1]
        profile = json.loads(trace.stderr)
        if opts.feedback and profile.get("samples"):
            path = work / "training.json"
            path.write_bytes(trace.stderr)
            builds["trained"] = [DRIVER, "-" + opts.opt, "--profile-use", path, src]
        images = {k: work / k for k in builds}
        for k, cmd in builds.items():
            cmd.extend(["-o", images[k]])
        cold = interleave(builds, opts.build_rounds)
        commands = {k: [exe, *args] for k, exe in images.items()}
        if opts.time_lua:
            commands["lua"] = baseline
        elapsed = interleave(commands, opts.rounds, opts.warmups, expected)
        data = {
            "source": str(src.relative_to(ROOT)),
            "args": args,
            "stdout": expected.decode("ascii").strip(),
            "mode": report["mode"],
            "conditional": report["conditional"],
            "observed": profile["mode"],
            "interpreter": report["interpreter"],
            "versions": {},
        }
        for k, t in elapsed.items():
            entry = {"launch": summary(t)}
            if k in cold:
                entry["build"] = summary(cold[k])
                entry["file_bytes"] = images[k].stat().st_size
            data["versions"][k] = entry
        return data


def display(name, case):
    versions = case["versions"]
    for k, v in versions.items():
        median = v["launch"]["median_ms"]
        before = versions.get("before")
        ratio = (
            f"{before['launch']['median_ms'] / median:7.2f}x"
            if before and k in ("flua", "trained")
            else " " * 8
        )
        size = f"{v['file_bytes']:>10,}" if "file_bytes" in v else " " * 10
        build = f"{v['build']['median_ms']:8.2f}" if "build" in v else " " * 8
        print(f"{name:<12} {k:<9} {build} {median:9.3f} {size} {ratio}", flush=True)


ENV = {**os.environ, "FTLC_NOCACHE": "1"}


def cpu_name():
    if platform.system() == "Darwin" and shutil.which("sysctl"):
        result = subprocess.run(
            ["sysctl", "-n", "machdep.cpu.brand_string"],
            check=False,
            capture_output=True,
            text=True,
            timeout=5,
        )
        if result.returncode == 0 and result.stdout.strip():
            return result.stdout.strip()
    return platform.processor() or platform.machine()


def main():
    p = argparse.ArgumentParser(
        description=(
            "Compare cold builds and interleaved executable launches. Verify every run."
        )
    )
    p.add_argument("cases", nargs="*", help="workload names, default all")
    p.add_argument("--list", action="store_true")
    p.add_argument("--compare", type=Path, help="alternative FLua compiler")
    p.add_argument(
        "--reference",
        type=Path,
        default=Path(os.environ.get("FLUA_REFERENCE", BUILD / "lua55")),
    )
    p.add_argument(
        "--time-lua", action="store_true", help="include the reference in timed rounds"
    )
    p.add_argument(
        "--feedback",
        action="store_true",
        help="also time profile-guided builds trained on the same input",
    )
    p.add_argument("--opt", choices=("O0", "O3", "Os"), default="O3")
    p.add_argument("--rounds", type=int, default=11)
    p.add_argument("--build-rounds", type=int, default=3)
    p.add_argument("--warmups", type=int, default=2)
    p.add_argument("--json", type=Path, help="write raw samples to a new file")
    opts = p.parse_args()
    if opts.list:
        print("\n".join(CASES))
        return
    bad = set(opts.cases) - CASES.keys()
    if bad:
        p.error("unknown cases " + ", ".join(sorted(bad)))
    if min(opts.rounds, opts.build_rounds, opts.warmups) < 1:
        p.error("round counts must be positive")
    if opts.json and opts.json.exists():
        p.error(f"already exists: {opts.json}")
    opts.reference = opts.reference.resolve()
    if opts.compare:
        opts.compare = opts.compare.resolve()
    env = {
        "host": platform.platform(),
        "cpu": cpu_name(),
        "compiler": run([DRIVER, "--version"])[1].stdout.decode().strip(),
        "lua": run([opts.reference, "-v"])[1].stdout.decode().strip(),
        "opt": opts.opt,
        "rounds": opts.rounds,
        "build_rounds": opts.build_rounds,
        "warmups": opts.warmups,
        "feedback": opts.feedback,
    }
    if opts.compare:
        version = subprocess.run(
            [opts.compare, "--version"],
            capture_output=True,
            timeout=20,
            check=False,
            env=ENV,
        )
        if version.returncode == 0:
            env["comparison_compiler"] = version.stdout.decode(errors="replace").strip()
    print(f"{env['cpu']}    {env['compiler']}    -{opts.opt}")
    print(
        f"Median milliseconds including launch, {opts.rounds} rounds after {opts.warmups} warmups"
    )
    print("case         compiler     build       run      bytes    ratio")
    cases = {}
    for name in opts.cases or CASES:
        cases[name] = measure(name, opts)
        display(name, cases[name])
    if opts.json:
        with opts.json.open("x") as f:
            json.dump({"environment": env, "cases": cases}, f, indent=2)
            f.write("\n")


if __name__ == "__main__":
    main()
