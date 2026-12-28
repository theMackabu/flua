#!/usr/bin/env python3
import argparse
import json
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

if __package__:
    from .flua_targets import BUILD, HOSTS, ROOT, TARGETS, available, native
else:
    from flua_targets import BUILD, HOSTS, ROOT, TARGETS, available, native


def copy_examples(destination):
    source = ROOT / "examples"
    files = subprocess.check_output(["git", "-C", source, "ls-files", "-z"])
    for name in files.split(b"\0"):
        if name:
            path = Path(os.fsdecode(name))
            if not (source / path).is_file():
                continue
            (destination / path).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source / path, destination / path)


def assemble(dest, build, host, targets, examples):
    if not (build / "host").is_file() or (build / "host").read_text().strip() != host:
        raise SystemExit(f"no builds found for {host}")
    for target in targets:
        if not available(target, build):
            raise SystemExit(f"missing {host} compiler for {target}")

    stage = dest.parent / "staging"
    subprocess.run(
        [
            "meson",
            "install",
            "-C",
            build,
            "--quiet",
            "--no-rebuild",
            "--destdir",
            stage,
            "--tags",
            ",".join(["flua", *targets]),
        ],
        check=True,
    )
    installed = json.loads((build / "meson-info/intro-installed.json").read_text())

    def directory(file):
        path = Path(installed[str(file.resolve())])
        return stage / path.parent.relative_to(path.anchor)

    binaries = dest / "bin"
    share = dest / "share/flua"
    for src, dst in [(build / "flua", binaries), (ROOT / "LUA-LICENSE", share)]:
        dst.parent.mkdir(parents=True, exist_ok=True)
        directory(src).rename(dst)
    revision = (build / "revision").read_text().strip()
    if examples:
        copy_examples(share / "examples")
    desc = {
        "host": host,
        "targets": targets,
        "lua": "5.5.1",
        "ftlc": revision,
        "examples": examples,
    }
    (share / "manifest.json").write_text(json.dumps(desc, indent=2) + "\n")
    (dest / "README.md").write_text(
        "# FLua\n\nRun this compiler on "
        + host
        + ". Copy bin/flua alone for native builds. "
        "Keep optional flua-TARGET binaries next to it for cross-compilation. "
        "Running WASI modules needs Node with WASI support.\n\n"
        "\x60\x60\x60sh\n./bin/flua --list-targets\n./bin/flua -e \x27print(6*7)\x27\n\x60\x60\x60\n\n"
        "Third-party license information and the build manifest are in \x60share/flua\x60.\n"
    )


def main():
    parser = argparse.ArgumentParser(
        description=(
            "Build a relocatable FLua directory. Does not modify PATH or an existing "
            "installation."
        )
    )
    parser.add_argument("directory", type=Path, help="new, non-existing directory")
    parser.add_argument(
        "--host",
        choices=HOSTS,
        default=native(),
        help="platform on which FLua itself will run",
    )
    group = parser.add_mutually_exclusive_group()
    group.add_argument(
        "--target",
        choices=TARGETS,
        action="append",
        default=[],
        help="additional output target (repeatable)",
    )
    group.add_argument("--all-targets", action="store_true")
    parser.add_argument("--examples", action="store_true")
    parser.add_argument(
        "--skip-build", action="store_true", help="package existing compilers"
    )
    opts = parser.parse_args()
    dest = opts.directory.absolute()
    if dest.exists() or dest.is_symlink():
        parser.error(f"destination already exists: {dest}")
    targets = list(
        dict.fromkeys([opts.host, *(TARGETS if opts.all_targets else opts.target)])
    )
    build = BUILD
    host_file = build / "host"
    current_host = host_file.read_text().strip() if host_file.is_file() else native()
    if opts.host != current_host:
        build = build / "hosts" / opts.host
    if not opts.skip_build:
        configured = build / "targets"
        current = configured.read_text().split() if configured.is_file() else []
        if not set(targets).issubset(current):
            wanted = list(dict.fromkeys(current + targets))
            subprocess.run(
                [
                    "meson",
                    "setup",
                    "--reconfigure",
                    build,
                    ROOT,
                    "-Dcompiler_host=" + opts.host,
                    "-Dtargets=" + ",".join(wanted),
                ],
                check=True,
            )
        subprocess.run(["meson", "compile", "-C", build], check=True)
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest.parent, prefix=".flua-package-") as tmp:
        stage = Path(tmp) / "package"
        assemble(stage, build, opts.host, targets, opts.examples)
        if dest.exists() or dest.is_symlink():
            parser.error(f"destination already exists: {dest}")
        stage.rename(dest)
    print(f"{dest}/bin/flua ({opts.host} host, {', '.join(targets)})")


if __name__ == "__main__":
    main()
