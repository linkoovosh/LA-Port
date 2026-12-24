"""Read a Modmee log from the most recent core load. No game or input access."""
from argparse import ArgumentParser
from pathlib import Path
import re

CORE = re.compile(r"---- modmee core (\S+) loaded")
LEADS = {"lucia": "d058819f", "jason": "072b3ff4"}


def latest(lines):
    """Read newest session only, including when a core was hot reloaded."""
    current = []
    for line in lines:
        if CORE.search(line) or "[loader] ---- loader " in line:
            current.clear()
        if current or CORE.search(line):
            current.append(line.rstrip())
    return current


def check(lines, version, lead, require):
    lines = latest(lines)
    if not lines or CORE.search(lines[0])[1] != version:
        return 1, ["Wrong core or no load marker"]
    actor = LEADS[lead]
    ready = set()
    failures = []
    jaw = False
    applied = None
    candidates = set()
    submitted = False
    for line in lines:
        if "[loader]" in line and "init=" in line:
            if re.search(r"\binit=0\b", line):
                ready.add("load")
            else:
                failures.append("Core initialization failed")
        if "[loader]" in line and ("unloaded" in line or "unloading" in line):
            failures.append("Core unloaded")
        if ("outfit pool MISMATCH" in line or "outfit pool validation failed" in line
                or "outfit pool code differs from 1.0.2.1" in line):
            failures.append("Outfit pool validation failed. Check modmee_diagnostics.txt and the launcher version.")
        if "IRIS: renderer and material layout checks passed" in line:
            ready.add("iris-layout")
        if "IRIS: layout check failed" in line or "IRIS: incompatible " in line or "IRIS: FAULT " in line:
            failures.append("Iris renderer refused the current layout or faulted")
        # A successful F5 preview alone is not evidence of a player update.
        iris = re.search(r"IRIS: verified apply for (\w+) \(#([0-9A-Fa-f]{6})\)", line)
        if iris:
            applied = iris[2].lower() if iris[1].lower() == actor else None
            ready.discard("iris-apply")
        if "IRIS: player actor " in line:
            if f"player actor {actor}" not in line.lower():
                applied = None
        if applied and f"iris: material player #{applied} 4/4 readback 1" in line.lower():
            ready.add("iris-apply")
        if "face display: refresh disabled" in line:
            failures.append("Face refresh disabled")
        if "face display: layout ready" in line:
            ready.add("face-layout")
        if "face slider:" in line:
            jaw = bool(re.search(r"face slider: jaw_(?:s|wm|f|u) .*\(mesh, character "+actor, line.lower()))
            submitted = False
        if "pad lock: off" in line or "pad lock: on" in line:
            jaw = False
        if "face display: refresh 1 (" in line:
            ready.add("face-layout")
            submitted = jaw
        if "face display: refresh pending" in line:
            submitted = False
        if jaw and re.search(lead+r"'s face reshaped - [1-9]\d* of ", line.lower()):
            if submitted:
                ready.add("jaw")
        if "gameplay timing:" in line:
            candidates.clear()
        for part in ("script program", "menu controls", "ViceNet"):
            if "  "+part+" avg " in line:
                candidates.add(part)
        if len(candidates)==3:
            ready.add("timing")
    if failures:
        return 1, list(dict.fromkeys(failures))
    missing = (set(require) | {"load"}) - ready
    result = ["Observed " + ", ".join(sorted(ready))]
    if missing:
        result.append("Missing evidence for " + ", ".join(sorted(missing)))
        return 2, result
    return 0, result


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--version", required=True)
    parser.add_argument("--lead", choices=LEADS, default="lucia")
    parser.add_argument("--require", nargs="+", choices=["face-layout","iris-layout","jaw","iris-apply","timing"],
                        default=["face-layout","iris-layout"])
    args = parser.parse_args()
    with args.log.open(encoding="utf-8", errors="replace") as f:
        status, notes = check(f, args.version, args.lead, args.require)
    print(*notes, sep="\n")
    raise SystemExit(status)
