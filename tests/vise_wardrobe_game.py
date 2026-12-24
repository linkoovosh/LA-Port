"""The game wardrobe as it is built (vise_wardrobe.inc) in a small game of its own: whole starts of the game with a save in between.

VISE is a fake written from its documentation, the game's functions and tables are small copies. Needs Linux on x86-64, no game.
Also: the few lines in the other files that lead here.
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CXX = os.environ.get("CXX", "clang++")
SCENARIOS = "off life out-again not-here stands way-back calls".split()
BUILDS = {
    "sanitized": ["-O1", "-gline-tables-only", "-fno-strict-aliasing", "-fsanitize=address,undefined", "-no-pie", "-fno-sanitize-recover=all"],
    "fast": ["-O2"],
}
# the only lines outside vise_wardrobe.*: {file: [(line, what comes before it)]}
HOOKS = {
    "plugin.cpp": [
        ("struct CcRow; struct CcView; void vw_tick(); void vw_shutdown(); void vw_rows(CcView&); bool vw_press(const CcRow&, int);  // vise_wardrobe.inc", None),
        ('#include "vise_wardrobe.inc"  // the imported clothes in the game\'s own wardrobe (VISE 0.9.5; game_wardrobe, off)', '#include "garment_studio.inc"'),
    ],
    "local_garment.inc": [("    vw_tick();  // vise_wardrobe.inc", None)],
    "garment_studio.inc": [("        vw_rows(v);  // vise_wardrobe.inc", None), ("bool vw_on();  // vise_wardrobe.inc", None)],
    "creator.inc": [("    if(g_cc.page==P_WD-3 && !g_pe.on && !g_wear_cross && vw_press(r,chip))return;  // vise_wardrobe.inc", None)],
    "import_ui.inc": [("    vw_shutdown();  // vise_wardrobe.inc", "    iu::shutdown();")],
}


def hooks():
    for name, lines in HOOKS.items():
        text = (ROOT / "source/src" / name).read_text(encoding="utf-8").splitlines()
        assert sum("vise_wardrobe.inc" in l for l in text) == len(lines), name
        for line, before in lines:
            assert text.count(line) == 1, (name, line)
            assert before is None or text[text.index(line) - 1].startswith(before), (name, line)
    print(f"hook lines: {sum(map(len, HOOKS.values()))} in {len(HOOKS)} files", flush=True)


def build(folder, name):
    exe = Path(folder) / name
    subprocess.run([CXX, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Wno-missing-field-initializers", *BUILDS[name],
                    "-I", str(ROOT / "source/src"), str(ROOT / "tests/vise_wardrobe_game.cpp"), "-o", str(exe), "-pthread"], check=True)
    return exe


def run(folder, exe, scenario):
    done = subprocess.run([str(exe), scenario], cwd=folder, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    print(f"{exe.name}: {done.stdout.strip()}", flush=True)
    return done.returncode == 0


def main():
    hooks()
    with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor(6) as pool:
        exes = list(pool.map(lambda n: build(folder, n), BUILDS))
        jobs = [(folder, exe, s) for exe in exes for s in SCENARIOS]
        if not all(list(pool.map(lambda j: run(*j), jobs))):
            raise SystemExit("The game wardrobe checks failed")


if __name__ == "__main__":
    main()
