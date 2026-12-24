"""The face sliders' step with F5 closed (#123): no faulting reads, no search or walk of the whole memory on the game's
thread, few reads, and the face stays on while the game dresses the body or shows a copy of them on the item wheel.

The real facemesh.inc, slider step (sculpt.inc) and shared-head check (creator.inc) run over a simulated game memory."""
from pathlib import Path
import subprocess
import sys
import tempfile

here = Path(__file__).resolve().parent
src = here.parent / "source/src"
sculpt, creator, story = ((src / n).read_text(encoding="utf-8", errors="replace") for n in ("sculpt.inc", "creator.inc", "story_repair.inc"))
CASES = ("steady", "crowd", "pause", "other head", "look off", "exchange", "dressing", "wheel", "many heads")


def part(text, left, right):
    start = text.index(left)
    return text[start:text.index(right, start)]


with tempfile.TemporaryDirectory() as work:
    temp = Path(work)
    (temp / "slider.inc").write_text(part(sculpt, "enum { FS_SW", "bool g_fs_dirty") + part(sculpt, "float fs_ss(", "bool fs_any()"))
    check = part(creator, "fs_tick([](uintptr_t head) {", "\n    });")
    (temp / "shared.inc").write_text(part(story, "bool story_model(", "std::vector<Item> story_restore(") + "bool shared(uintptr_t head) {" + check.split("{", 1)[1] + "\n}\n")
    exe = temp / "cost"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wno-format-security",
                    "-I", str(src), "-I", str(temp), str(here / "face_cost.cpp"), "-o", str(exe)], check=True)
    todo = [c for c in CASES if len(sys.argv) < 2 or c in sys.argv[1:]]
    runs = [(c, subprocess.Popen([exe, c], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)) for c in todo]
    bad = []
    for case, p in runs:
        out = p.communicate(timeout=300)[0]
        print(out, end="")
        if p.returncode:
            bad.append(case)
    print(f"face_cost: {len(runs) - len(bad)}/{len(runs)} cases pass")
    sys.exit(1 if bad else 0)
