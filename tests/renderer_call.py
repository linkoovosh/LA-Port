"""The call that tells the renderer about a changed face, on 17 official runner builds.

tests/renderer_builds.txt holds the bytes of each build's callback and of the functions it calls (written by
tests/_renderer_builds_fixture.py). They are data for the reader in source/src/core/renderer_call.hpp and for the live
resolver in source/src/face_display.inc; nothing from them is executed.
"""
from pathlib import Path
import subprocess
import tempfile

here = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as work:
    exe = Path(work) / "renderer_call"
    subprocess.run(["clang++", "-std=c++20", "-O2", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-I", str(here.parent / "source/src"), str(here / "renderer_call.cpp"), "-o", str(exe)], check=True)
    subprocess.run([str(exe), str(here / "renderer_builds.txt")], check=True)
print("PASS the renderer's range update is found by what the callback does")
