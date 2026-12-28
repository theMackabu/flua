import argparse
import os
import platform
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("FLUA_BUILD_DIR", ROOT / "build")).resolve()
TARGETS = []
DEFINES = {}
HOSTS = {}
PLATFORMS = {}
IMAGE_VARIABLES = {}
for row in Path(__file__).with_name("targets.txt").read_text().splitlines():
    if not row.strip() or row.lstrip().startswith("#"):
        continue
    name, arch, system, machines, docker, image = row.split()
    if name in TARGETS or (docker == "-") != (image == "-"):
        raise ValueError(f"inconsistent target record for {name}")
    TARGETS.append(name)
    DEFINES[name] = (f"-DFTL_ARCH_{arch}", f"-DFTL_OS_{system}")
    if machines != "-":
        HOSTS[name] = machines.split(",")
    if docker != "-":
        PLATFORMS[name] = docker
        IMAGE_VARIABLES[name] = image


def native():
    key = f"{platform.system()}-{platform.machine()}"
    for host, supported in HOSTS.items():
        if key in supported:
            return host
    raise SystemExit(f"unsupported build host {key}")


def driver_path(target, build=BUILD, variant="flua"):
    host = (build / "host").read_text().strip()
    targets = (build / "targets").read_text().split()
    primary = host if host in targets else targets[0]
    return build / (variant if target == primary else f"{variant}-{target}")


def available(target, build=BUILD):
    return (
        (build / "targets").is_file()
        and target in (build / "targets").read_text().split()
        and driver_path(target, build).is_file()
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(
        description=(
            "Shared backend catalog for packaging and cross-platform test runners."
        )
    )
    parser.add_argument(
        "--defines", choices=TARGETS, help="print FTLC arch and OS macros"
    )
    opts = parser.parse_args()
    if opts.defines:
        print(*DEFINES[opts.defines])
    else:
        print(native())
