"""Package the buildable port and pinned PicoDrive inputs beside the firmware."""
from pathlib import Path
import subprocess
import sys
from zipfile import ZIP_DEFLATED, ZipFile
from card import DEMO_FILES

PORT = (
    "README.md", "Makefile", "uEnv.txt", "LICENSE", "NOTICE", "licenses/*.txt", "docs/*", "assets/*",
    ".github/ISSUE_TEMPLATE/*.md",
    "patches/*", "src/*", "tools/*.c", "tools/*.py", "tools/*.sh", "tests/*.c", "tests/*.py",
    "demos/SGDK-LICENSE.txt", "demos/BUILD.md", "demos/tools/*.c",
    "demos/pico-*/Makefile", "demos/pico-*/README.md",
    "demos/pico-*/src/*.c", "demos/pico-*/tools/*.py", "demos/pico-signal-relay/assets/*.png",
    "demos/pico-signal-relay/assets/score.wav",
    *(f"demos/dist/{name}" for name in DEMO_FILES),
)
CORE = ("AUTHORS", "COPYING", "pico", "cpu", "platform/common/upscale.h", "platform/common/input_pico.h")
SUBMODULES = ("cpu/cyclone", "pico/sound/emu2413")


def tracked(root, patterns=()):
    if not (root / ".git").exists():
        for item in patterns or (".",):
            path = root / item
            files = (path,) if path.is_file() else sorted(path.rglob("*"))
            for file in files:
                if file.is_file() and file.name != "Cyclone.s":
                    yield file.relative_to(root)
        return
    data = subprocess.check_output(["git", "-C", root, "ls-files", "-z", "--", *patterns])
    for item in data.decode().split("\0"):
        path = Path(item)
        if item and (root / path).is_file():
            yield path


def archive(root, target):
    with ZipFile(target, "w", ZIP_DEFLATED) as out:
        for glob in PORT:
            for path in sorted(Path(".").glob(glob)):
                if path.is_file():
                    out.write(path, path)
        install = Path(".deps/picodrive")
        for path in tracked(root, CORE):
            if any(path.is_relative_to(name) for name in SUBMODULES):
                continue
            if path.suffix.lower() in (".c", ".s", ".h", ".txt") or path.name in ("AUTHORS", "COPYING"):
                out.write(root / path, install / path)
        for name in SUBMODULES:
            path = root / name
            for file in tracked(path):
                if file.suffix.lower() in (".c", ".s", ".h", ".cpp", ".txt") or file.name in ("LICENSE", "Makefile"):
                    out.write(path / file, install / name / file)
        marker = root / ".pinned-revision"
        pin = marker.read_text() if marker.exists() else subprocess.check_output(
            ["git", "-C", root, "rev-parse", "HEAD"], text=True)
        out.writestr(str(install / ".pinned-revision"), pin)


if __name__ == "__main__":
    archive(Path(sys.argv[1]), Path(sys.argv[2]))
