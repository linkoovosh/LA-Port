#!/usr/bin/env python3
"""F5, Preview motion: Walk and Run on the model.

#87: "Preview motion" switched itself off at once. Modmee ended it after a third of a second when the game reported no
walking speed for the model, and in every saved log the game reported 0.00 (65 of 65), as the model is held in one place.
Now the model's legs decide. model_gait.cpp runs the plugin's own animation_preview.inc; whether the legs do move in the
game is not shown here, that takes the game (the log says it: "motion preview: after 2 s the legs ...").
"""
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(__file__).resolve().parents[1]
plugin = (root / "source/src/plugin.cpp").read_text()
readme = (root / "README.md").read_text()
wrong = 0

with tempfile.TemporaryDirectory() as tmp:
    exe = pathlib.Path(tmp) / "gait"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all", "-I", str(root / "source/src"), str(root / "tests/model_gait.cpp"),
                    "-o", str(exe)], check=True)
    out = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
    print((out.stdout + out.stderr).rstrip())
    wrong += out.returncode != 0

for text, where in [("bool walk_preview = true;", plugin), ('"walk_preview=1\\n"', plugin),
                    ('k == "walk_preview"', plugin), ("config: walk_preview=%d (GUESS", plugin),
                    ("| `walk_preview` |", readme)]:
    if text not in where:
        print("  WRONG missing:", text)
        wrong += 1

if wrong:
    sys.exit("FAIL the walk preview")
print("PASS the switch walk_preview is on by default, in modmee.ini, in the log and in the README")
