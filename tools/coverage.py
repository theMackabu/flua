import argparse
import re
import runpy
import subprocess
import tempfile
from collections import Counter
from pathlib import Path

if __package__:
    from .flua_targets import BUILD, ROOT
else:
    from flua_targets import BUILD, ROOT


def classify(driver, path):
    report = subprocess.run(
        [driver, "--explain-runtime", path],
        text=True,
        capture_output=True,
        timeout=30,
        check=False,
    )
    if report.returncode:
        raise RuntimeError(f"{path}: {report.stderr.strip()}")
    if "runtime omitted" in report.stdout:
        return "direct", "", (0, 0)
    mode = "selected" if "selected libraries" in report.stdout else "full"
    info = re.search(r"Guarded native entries for (\d+) of (\d+)", report.stdout)
    guarded = (int(info[1]), int(info[2])) if info else (0, 0)
    key = re.search(r"Needs Lua global '([A-Za-z0-9_]+)'", report.stdout)
    if key:
        return mode, key[1], guarded
    stop = re.search(r"stopped at (\w+)", report.stdout)
    return mode, stop[1] if stop else "entry", guarded


def measure(paths, driver, previous, verbose):
    counts, old, stops = Counter(), Counter(), Counter()
    mixed = fast = nested = 0
    for path in paths:
        mode, stop, guarded = classify(driver, path)
        fast += guarded[0]
        nested += guarded[1]
        mixed += int(guarded[0] > 0)
        counts[mode] += 1
        if stop:
            stops[stop] += 1
        before = None
        if previous:
            before, _, _ = classify(previous, path)
            old[before] += 1
        if verbose or (previous and before != mode):
            print("  ", path.name, before + " ->" if previous else "", mode, stop)
    total = sum(counts.values())
    trend = f"{old['direct']} -> " if previous else ""
    print(
        f"  Direct {trend}{counts['direct']}/{total}, selected libraries {counts['selected']}, full {counts['full']}"
    )
    if nested:
        print(
            f"  Guarded native entries in {mixed} runtime-dependent chunks, {fast}/{nested} nested functions"
        )
    if stops:
        print(
            "  First stops", ", ".join(f"{op} ({n})" for op, n in stops.most_common())
        )


def main():
    parser = argparse.ArgumentParser(
        description=(
            "Measure how many whole chunks need Lua. The input programs are never run."
        )
    )
    parser.add_argument(
        "inputs",
        nargs="*",
        type=Path,
        help="Lua sources or directories to scan recursively",
    )
    parser.add_argument("--driver", type=Path, default=BUILD / "flua")
    parser.add_argument("--compare", type=Path, help="older FLua compiler")
    parser.add_argument("-v", "--verbose", action="store_true")
    options = parser.parse_args()

    def group(name, paths):
        print(name)
        measure(
            sorted(paths),
            options.driver.resolve(),
            options.compare.resolve() if options.compare else None,
            options.verbose,
        )

    if options.inputs:
        sources = set()
        for path in options.inputs:
            if path.is_dir():
                sources.update(path.rglob("*.lua"))
            else:
                sources.add(path)
        group("Custom corpus", sources)
        return
    group("Compiler fixtures", (ROOT / "tests/fixtures").glob("*.lua"))
    with tempfile.TemporaryDirectory() as d:
        generators = runpy.run_path(str(ROOT / "tests/differential.py"))
        generated = []
        for name in ("arithmetic", "flow"):
            path = Path(d) / (name + ".lua")
            path.write_text("\n".join(generators[name]()))
            generated.append(path)
        group("Differential chunks", [*(ROOT / "tests").glob("*.lua"), *generated])
    group(
        "Upstream Lua test scripts (analysis only)",
        (ROOT / "vendor/lua/testes").glob("*.lua"),
    )


if __name__ == "__main__":
    main()
