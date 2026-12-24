"""The reader of FurrVI Studio's saved looks (furrvi_looks.hpp, furrvi_files.hpp) on made-up files, with the sanitizers on."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

root = Path(__file__).resolve().parents[1]
with TemporaryDirectory() as d:
    exe = Path(d) / 'looks'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-g', '-Wall', '-Wextra', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', root / 'source/src', root / 'tests/furrvi_looks.cpp', '-o', exe], check=True)
    subprocess.run([exe, d], check=True)
