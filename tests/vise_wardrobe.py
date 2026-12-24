"""Imported clothes in the game's wardrobe: the steps per garment against a fake VISE, the protection of the save, the file.

The fake VISE is written from VISE's documentation. Nothing here needs the game, VISE or a network.
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CXX = os.environ.get("CXX", "clang++")
RUNS = (  # two builds, both at the same time
    ("sanitized", ["-O0", "-gline-tables-only", "-fno-strict-aliasing", "-fsanitize=address,undefined", "-no-pie", "-fno-sanitize-recover=all"], []),
    ("fast", ["-O2"], []),
)


def run(folder, name, flags, scenarios):
    exe = Path(folder) / name
    subprocess.run([CXX, "-std=c++20", "-Wall", "-Wextra", "-Werror", *flags, "-I", str(ROOT / "source/src"),
                    str(ROOT / "tests/vise_wardrobe.cpp"), "-o", str(exe), "-pthread"], check=True)
    done = subprocess.run([str(exe), *scenarios], cwd=folder, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    print(name + "\n" + done.stdout, flush=True)
    return done.returncode == 0


def main():
    with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor() as pool:
        if not all(list(pool.map(lambda r: run(folder, *r), RUNS))):
            raise SystemExit("The wardrobe checks failed")


if __name__ == "__main__":
    main()
