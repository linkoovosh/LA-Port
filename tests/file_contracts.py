"""Check the same byte and record contracts on Linux and Windows."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

root = Path(__file__).resolve().parents[1]
with TemporaryDirectory() as tmp:
    exe = Path(tmp)/"contracts"
    subprocess.run(["clang++", "-std=c++20", "-fsanitize=address,undefined",
                    "-I", root/"source/src", root/"tests/file_contracts.cpp", "-o", exe], check=True)
    subprocess.run([exe], cwd=tmp, check=True)
