"""Exercise the production height and animation copy callbacks without a game.

Run python3 tests/hatframes.py for this checkout or pass --revision 8c971fe
to run the identical scenarios on the original 0.31.12 implementation.
"""
from pathlib import Path
import argparse
import os
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]


def read_source(name, revision):
    path = "source/src/" + name
    if revision:
        return subprocess.check_output(
            ["git", "show", revision + ":" + path], cwd=ROOT, text=True
        )
    return (ROOT / path).read_text(encoding="utf-8")


def section(text, start, stop):
    first = text.index(start)
    return text[first:text.index(stop, first)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--revision", help="read production code from this git revision")
    revision = parser.parse_args().revision
    jiggle = read_source("jiggle.inc", revision)
    pose = read_source("posehook.inc", revision)
    callbacks = (
        section(pose, "inline void st_qrot(", "constexpr uint64_t ST_HOOK_MAGIC")
        + section(jiggle, "struct HlBody {", "bool hl_job_frame(")
        + section(jiggle, "std::atomic<int> g_hl_copy{", "void hl_fault();")
    )
    host = Path(__file__).with_suffix(".cpp").read_text(encoding="utf-8")
    source = host.replace("// PRODUCTION CALLBACKS", callbacks)
    cases = ("stable", "rotating", "owner", "map", "capture", "mismatch", "duplicate", "jobs", "stale", "wrong-source")
    failed = []
    with tempfile.TemporaryDirectory() as folder:
        exe = Path(folder) / "hatframes"
        subprocess.run(
            [os.environ.get("CXX", "clang++"), "-std=c++20", "-O1", "-g", "-Wall",
             "-fno-strict-aliasing", "-fsanitize=address,undefined", "-no-pie",
             "-fno-sanitize-recover=all", "-x", "c++", "-", "-o", str(exe)],
            cwd=folder, input=source, text=True, check=True,
        )
        for scenario in cases:
            if subprocess.run([str(exe), scenario], cwd=folder).returncode:
                failed.append(scenario)
    if failed:
        raise SystemExit("Failed " + ", ".join(failed))
    print("Passed all", len(cases), "height and frame alignment scenarios")


if __name__ == "__main__":
    main()
