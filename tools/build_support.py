import shutil
import subprocess
import sys
from pathlib import Path


def depfile(path, output, inputs):
    def escape(item):
        return str(item).replace("$", "$$").replace(" ", "\\ ").replace("#", "\\#")

    deps = " ".join(escape(item) for item in sorted(inputs))
    Path(path).write_text(f"{escape(output)}: {deps}\n")


def backend(unity, output):
    body, marker, _ = Path(unity).read_text().partition('#include "driver/cache.cpp"')
    if not marker or not body.endswith("\n"):
        raise SystemExit(f"{unity}: cannot locate the end of the FTLC backend")
    Path(output).write_text(body)


def embed(program, source, target, output, deps):
    src = Path(source)
    subprocess.run([program, src, Path(output).parent, target], check=True)
    depfile(deps, output, [src, *src.rglob("*")])


def image(program, ftlc, binary, source):
    args = [Path(item).absolute() for item in (program, binary, source)]
    subprocess.run(args, cwd=ftlc, check=True)


def verify(second, third, output):
    if Path(second).read_bytes() != Path(third).read_bytes():
        raise SystemExit("FTLC bootstrap failed: stages two and three differ")
    shutil.copy(second, output)


if __name__ == "__main__":
    actions = {"backend": backend, "embed": embed, "image": image, "verify": verify}
    actions[sys.argv[1]](*sys.argv[2:])
