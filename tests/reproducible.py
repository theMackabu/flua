import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from flua_targets import BUILD, IMAGE_VARIABLES, PLATFORMS, ROOT

HOST = (BUILD / "host").read_text().strip()
CASES = (
    "tests/fixtures/argv.lua",
    "tests/fixtures/fib.lua",
    "tools/workloads/generator.lua",
    "tools/workloads/particles.lua",
    "tools/workloads/sort.lua",
    "tests/fixtures/streams/metrics.lua",
    "tests/fixtures/streams/samples.lua",
    "tests/mixed/inherited.lua",
    "tests/mixed/sequence_chain.lua",
    "tests/mixed/numeric_guards.lua",
    "tests/mixed/borrowed_inputs.lua",
    "tests/proofs/append.lua",
    "tests/proofs/metatables.lua",
    "tests/proofs/protected.lua",
    "tests/proofs/thread_roots.lua",
    "tests/proofs/live_threads.lua",
)

COMPARE = """
set -euo pipefail
export FTLC_NOCACHE=1 FTLC_JOBS=3
for target in "$1" wasm32-wasi; do
    count=0
    for f in *.lua; do
        /kit/bin/flua --target="$target" "-$2" "$f" -o "/tmp/$f.out"
        cmp "$target/$f.out" "/tmp/$f.out"
        count=$((count+1))
    done
    echo "$1 targeting $target at -$2 matched $count executables"
done
"""


def main():
    parser = argparse.ArgumentParser(
        description=(
            "Compare output bytes from the native driver and a Linux-hosted kit.\n"
            "\n"
            "Build the companion drivers first, for example with\n"
            "meson setup build/hosts/x64-linux -Dcompiler_host=x64-linux "
            "-Dtargets=native,wasm32-wasi\n"
            "meson compile -C build/hosts/x64-linux\n"
            "The Docker image must be local and include Bash and cmp.\n"
        )
    )
    parser.add_argument("--host", required=True, choices=PLATFORMS)
    parser.add_argument(
        "--image", help="local Docker image matching the companion host"
    )
    parser.add_argument("--opt", choices=["O0", "O3", "Os"], default="O3")
    options = parser.parse_args()
    if HOST == options.host:
        parser.error("choose a host different from the native compiler")
    image = options.image or os.environ.get(IMAGE_VARIABLES[options.host])
    if not image:
        parser.error("supply --image for the Linux compiler host")
    with tempfile.TemporaryDirectory(prefix="flua-repro-") as tmp:
        kit = Path(tmp) / "kit"
        work = Path(tmp) / "inputs"
        work.mkdir()
        for path in CASES:
            dest = work / Path(path).name
            if dest.exists():
                raise ValueError(f"duplicate reproducibility input name: {dest.name}")
            shutil.copyfile(ROOT / path, dest)
        subprocess.run(
            [
                sys.executable,
                ROOT / "tools/package.py",
                "--skip-build",
                "--host",
                options.host,
                "--target=wasm32-wasi",
                kit,
            ],
            check=True,
            timeout=60,
        )
        for target in (options.host, "wasm32-wasi"):
            (work / target).mkdir()
            for path in sorted(work.glob("*.lua")):
                subprocess.run(
                    [
                        BUILD / "flua",
                        "--target=" + target,
                        "-" + options.opt,
                        path.name,
                        "-o",
                        work / target / (path.name + ".out"),
                    ],
                    env={**os.environ, "FTLC_NOCACHE": "1", "FTLC_JOBS": "3"},
                    cwd=work,
                    check=True,
                    timeout=40,
                )
        subprocess.run(
            [
                "docker",
                "run",
                "--rm",
                "--pull=never",
                "--network=none",
                "--read-only",
                "--platform=" + PLATFORMS[options.host],
                "--tmpfs",
                "/tmp:rw,size=256m",
                "--mount",
                f"type=bind,source={kit},target=/kit,readonly",
                "--mount",
                f"type=bind,source={work},target=/inputs,readonly",
                "-w",
                "/inputs",
                "--entrypoint=/bin/bash",
                image,
                "-c",
                COMPARE,
                "bash",
                options.host,
                options.opt,
            ],
            check=True,
            timeout=300,
        )


if __name__ == "__main__":
    main()
