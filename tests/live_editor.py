"""A previous core, an untouched slider and the wrong actor cannot verify this edit."""
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools"))
from check_live_editor import check

load = """---- modmee core sample loaded
[loader] core loaded (live_20.dll), init=0
IRIS: renderer and material layout checks passed
face display: layout ready (combined)
"""
slider = "face slider: jaw_wm 0.00500 (mesh, character d058819f, editor copy 1, cross 0, swap 0)\n"
move = "face mesh: Lucia's face reshaped - 1806 of 8983 vertices moved, at most 3.0 mm\n"
sent = "face display: refresh 1 (renderer callback)\n"
error = "face display: refresh disabled: renderer range update has a different calling sequence\n"
iris = "IRIS: verified apply for d058819f (#6B4AE9), player after F5 closes\n"
eye = "IRIS: material player #6b4ae9 4/4 readback 1 descriptors\n"
timing = "gameplay timing: sample\n  script program avg 0\n  menu controls avg 0\n  ViceNet avg 0\n"
good = load + slider + sent + move + iris + eye + timing

def expect(log, status, *required):
    got, notes = check(log.splitlines(), "sample", "lucia", required)
    assert got == status, (status, got, notes)

for stop in ("outfit pool MISMATCH", "outfit pool code differs from 1.0.2.1 - stopping",
             "outfit pool validation failed (enter unreadable) - stopping before editor input"):
    expect(good + stop, 1)
    expect(good + stop + "\n" + good, 0)
expect(good, 0, "face-layout", "iris-layout", "jaw", "iris-apply", "timing")
expect(load + slider + error + move, 1, "jaw")
expect(load + error + good, 0, "jaw")
expect(good + load, 2, "jaw")
expect(good + "[loader] ---- loader 0.4.3 started", 1, "jaw")
expect(load.replace("init=0", "init=1"), 1)
expect(load.replace("core sample", "core other"), 1)
expect(load + sent + slider + move, 2, "jaw")
expect(load + slider + move, 2, "jaw")
expect(load + slider + sent + move.replace("Lucia","Jason"), 2, "jaw")
expect(load + slider + sent + move.replace("1806","0"), 2, "jaw")
expect(load + slider + sent + "pad lock: off\n" + move, 2, "jaw")
expect(load + iris + eye.replace("player","F5"), 2, "iris-apply")
expect(load + iris + eye.replace("ae9","acc"), 2, "iris-apply")
expect(load + iris + eye.replace("readback 1","readback 0"), 2, "iris-apply")
expect(load + "IRIS: incompatible renderer at +4f669b0", 1)
expect(load + "gameplay timing: 729 script ticks peak start + ViceNet", 2, "timing")
print("PASS newest core only, no stale actor or layout-only success, separate upload and player eye readbacks")
