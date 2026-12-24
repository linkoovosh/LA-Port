"""Save an F5 profile and apply it to an offline test copy of the pedestrian banks."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import stat
import sys
import tempfile
import uuid

sys.path.insert(0, str(Path(__file__).resolve().parent))
from stock_colours import EYES, NAMES, check, parse, read_bank, rebuild

HEADER = "Modmee shared RGB 1"
PROFILE = "modmee_shared.tsv"
STATE = "modmee_shared.json"


def label(k):
    names = {v: n.title() for n, v in NAMES.items()}
    return ("Iris " if k in EYES else "Fabric ") + names.get(k, k)


def init(plugins, targets, values):
    check(plugins.is_dir(), "Missing plugins folder")
    edits = parse(values)
    keys = parse([n + "=unused" for n in targets])
    if not keys:
        keys = dict.fromkeys(list(NAMES.values()) + sorted(EYES))
    keys.update(edits)
    check(1 <= len(keys) <= 16, "Select 1 to 16 maps")
    check(all(re.fullmatch("[a-fA-F0-9]{6}", v) for v in edits.values()), "Expected RRGGBB")
    with (plugins / PROFILE).open("x", encoding="ascii", newline="\n") as f:
        print(HEADER, file=f)
        for k in keys:
            print(k, edits.get(k, "-").upper(), label(k), sep="\t", file=f)


def profile(path):
    check(path.stat().st_size <= 4096, "Profile too large")
    lines = path.read_text(encoding="ascii").splitlines()
    check(2 <= len(lines) <= 17 and lines[0] == HEADER, "Invalid profile")
    seen, edits = set(), {}
    for line in lines[1:]:
        key, value, name = line.split("\t")
        check(re.fullmatch("[a-f0-9]{16}", key) and key not in seen and name == label(key),
              "Invalid map or label")
        seen.add(key)
        if value != "-":
            check(re.fullmatch("[A-F0-9]{6}", value), "Invalid RGB")
            edits[key] = value
    return edits


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def regular(path):
    s = path.lstat()
    check(stat.S_ISREG(s.st_mode) and s.st_nlink == 1 and
          not getattr(s, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT,
          f"Expected an independent local file at {path}")


def apply(source, dest, edits):
    source, dest = source.resolve(strict=True), dest.resolve(strict=True)
    check(source.is_dir() and dest.is_dir() and not source.is_relative_to(dest) and
          not dest.is_relative_to(source), "Use separate original and test peds folders")
    banks = sorted(p.name for p in source.glob("ttdb_peds_*_3.ttpf")
                   if re.fullmatch(r"ttdb_peds_[0-9]+_3\.ttpf", p.name))
    check(banks and not (source / STATE).exists(), "Original banks required")
    state = dest / STATE
    previous = {}
    if state.exists() or state.is_symlink():
        regular(state)
        previous = json.loads(state.read_text(encoding="ascii"))
        check(isinstance(previous, dict) and previous.keys() <= set(banks), "Invalid test bank history")
    groups = {}
    remaining = set(edits)
    pixels = 0
    for name in banks:
        bank = read_bank(source / name)
        for key, rgb in edits.items():
            if int(key, 16) in bank.keys:
                check(key in remaining, "Duplicate map in banks")
                remaining.remove(key)
                from characters.pool import Record
                r = Record(*bank.desc[bank.keys.index(int(key, 16))])
                pixels += r.w * r.h
                check(pixels <= 32 << 20, "Process fewer large textures at once")
                groups.setdefault(name, {})[key] = rgb
    check(not remaining, f"Missing texture keys {sorted(remaining)}")
    names = sorted(groups.keys() | previous.keys())
    if not names:
        print("No shared changes")
        return
    check(dest.name == "peds", "Expected a test peds folder")
    with tempfile.TemporaryDirectory(dir=dest.parent) as temp:
        stage = Path(temp)
        result, before, changes = {}, {}, []
        for n in names:
            src, dst = source / n, dest / n
            regular(dst)
            original = digest(src)
            before[n] = digest(dst)
            old = previous.get(n, {"original": original, "exported": original})
            check(old["original"] == original and before[n] == old["exported"],
                  f"Unexpected bank version or external changes in {n}")
            if n in groups:
                if {k: v["rgb"] for k, v in old.get("textures", {}).items()} == groups[n]:
                    result[n] = old
                    continue
                rec = rebuild(src, stage / n, groups[n], {})
                check(rec["original"] == original, "Original changed during export")
                result[n] = rec
            else:
                shutil.copyfile(src, stage / n)
                check(digest(stage / n) == original, "Restore verification failed")
            changes.append(n)
        if not changes:
            print("Profile already applied. Verified bank hashes.")
            return
        (stage / STATE).write_text(json.dumps(result, indent=2), encoding="ascii")
        # Only touch the private copy. Retain the last files outside peds for recovery.
        backup = dest.parent / ("modmee-backup-" + uuid.uuid4().hex)
        backup.mkdir()
        print("Previous files in", backup, flush=True)
        if state.exists():
            shutil.copyfile(state, backup / STATE)
        moved = []
        try:
            for n in changes:
                dst = dest / n
                regular(dst)
                check(digest(dst) == before[n], "Test bank changed, close the game")
                dst.rename(backup / n)
                moved.append(n)
                (stage / n).rename(dst)
                expected = result[n]["exported"] if n in result else previous[n]["original"]
                check(digest(dst) == expected, "Installed checksum mismatch")
            (stage / STATE).replace(state)
        except BaseException:
            for n in reversed(moved):
                (backup / n).replace(dest / n)
            raise
        print("Verified test banks", changes)


def main():
    check(__debug__, "Run without -O")
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="mode", required=True)
    new = sub.add_parser("init")
    new.add_argument("plugins", type=Path)
    new.add_argument("--target", action="append", default=[])
    new.add_argument("--set", action="append", default=[])
    for name in ("apply", "restore"):
        cmd = sub.add_parser(name)
        if name == "apply":
            cmd.add_argument("plugins", type=Path)
        cmd.add_argument("original_peds", type=Path)
        cmd.add_argument("test_peds", type=Path)
    args = p.parse_args()
    if args.mode == "init":
        init(args.plugins, args.target, args.set)
        print("Shared profile ready. Open Face or Clothes in F5.")
    else:
        edits = profile(args.plugins / PROFILE) if args.mode == "apply" else {}
        apply(args.original_peds, args.test_peds, edits)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, AssertionError, OSError, TypeError, KeyError, IndexError) as err:
        raise SystemExit(f"Shared colours stopped - {err or 'unsupported bank'}") from None
