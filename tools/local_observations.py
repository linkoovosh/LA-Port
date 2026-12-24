"""Build optional per-user files from verified observations, never from C++ includes."""
import argparse
import json
import os
import re
import tempfile
from collections import defaultdict
from pathlib import Path

BUILD = "1.0.2.1"
VERSION = "0.38.1"  # Observation file format, independent of editor patch releases.


def require(ok, why):
    if not ok:
        raise ValueError(why)


def key(value, width=8):
    require(isinstance(value, str) and re.fullmatch(r"[0-9a-fA-F]{%d}" % width, value)
            and int(value, 16), "bad or zero identifier")
    return value.lower()


def colour_rows(samples):
    seen = set()
    for item, variant, zone, r, g, b in samples:
        pair = key(item), key(variant)
        require(pair not in seen, "duplicate colour")
        seen.add(pair)
        require(all(type(x) is int for x in (zone, r, g, b)) and zone in range(3)
                and 0 < b <= g < r <= 248, "bad zone or median")
        yield "%s %s %d %d %d %d" % (*pair, zone, r, g, b)


def scan(items, stats, extra):
    # Classification credit to KLVS and Z-ROX. Read the existing header in
    # place. No item list, texture pool or RGB data is bundled with this tool.
    header = (Path(__file__).resolve().parents[1] / "source/src/zrox_tables.hpp").read_text()
    zones = {}
    for z, name in enumerate(("BODY_LOWER", "BODY_UPPER", "HEADS")):
        block = header.split(" " + name + "[", 1)[1].split("};", 1)[0]
        for item in re.findall(r"0x([0-9a-fA-F]+)u", block):
            zones[item.lower()] = z
    for item, z in extra.items():
        require(zones.setdefault(key(item), z) == z and type(z) is int and z in range(3),
                "invalid or conflicting zone")
    medians, textures = {}, defaultdict(set)
    for line in stats.read_text().splitlines():
        if not line.strip():
            continue
        k, *fields = line.split()
        if fields in (["missing"], ["decode_error"]):
            continue
        w, h, mips, tile, count, r, g, b = map(int, fields)
        if w > 0 and h > 0 and mips > 1 and 1024 <= count <= w*h and count*100 >= w*h:
            if 0 < b <= g < r <= 248:
                require(medians.setdefault(key(k, 16), (r, g, b)) == (r, g, b),
                        "conflicting texture medians")
    for line in items.read_text().splitlines():
        if not line.strip():
            continue
        fields = line.split()
        require(len(fields) in (6, 7), "bad item scan")
        item, parent, preset, variant, tex, guid = fields[-6:]
        if item.lower() in zones:
            textures[key(item), key(variant)].add(tex.lower())
    for (item, variant), keys in textures.items():
        if len(keys) == 1:
            rgb = medians.get(next(iter(keys)))
            if rgb:
                yield [item, variant, zones[item], *rgb]


def variations(doc, paths):
    # Join only resources of known rig with independently verified originals.
    # A state in a GUID map alone never counts as a sighting.
    bases, found, conflicts = {}, {}, set()
    for row in doc["originals"]:
        h = key(row["item"])
        require(h not in bases, "duplicate original")
        bases[h] = row
    for path in paths:
        for resource, outfits in json.loads(path.read_text(encoding="utf-8")).items():
            rig = doc["resources"].get(resource)
            if rig not in ("male", "female"):
                continue
            for outfit in outfits:
                for part in outfit.get("items", []):
                    h = part.get("item")
                    if h not in bases or not part.get("state_guids") or not part.get("guid"):
                        continue
                    base = bases[h]
                    if base["sex"] != (1 if rig == "male" else 2):
                        continue
                    v = key(part["state"])
                    if v == base["orig"] or ("allowed" in base and v not in base["allowed"]):
                        continue
                    pairs = sorted(part["state_guids"])
                    mapping = dict(pairs)
                    if len(mapping) != len(pairs) or mapping.get(v) != part["guid"]:
                        continue
                    if not mapping.get(base["orig"]) or mapping[base["orig"]] == part["guid"]:
                        continue
                    evidence = [rig, h, v, part["guid"], part["layer"], part["drawable"],
                                part.get("preset"), part.get("colour_tag"), pairs]
                    record = dict(base, state=v, evidence=evidence)
                    if v in base.get("titles", {}):
                        record["title"] = base["titles"][v]
                    old = found.setdefault((h, v), record)["evidence"]
                    if old[:7] != evidence[:7] or old[8] != pairs:
                        conflicts.add((h, v))
    for pair, row in found.items():
        if pair not in conflicts:
            yield row


def state_rows(records):
    families, originals, seen = {}, {}, set()
    for x in sorted(records, key=lambda x: (key(x["item"]), key(x["state"]))):
        h, orig, v, slot = (key(x[k]) for k in ("item", "orig", "state", "slot"))
        kind, sex, source = x["kind"], x["sex"], x["source"]
        require(type(kind) is int and (0 <= kind <= 21 or 26 <= kind <= 28)
                and type(sex) is int and sex in (1, 2), "unsupported kind or rig")
        require(source in ("catalogue", "people", "library"), "unknown source")
        owner = key(x["owner"], 16) if source == "people" else "0"*16
        require(source == "people" or x["owner"] == "0", "unexpected owner")
        identity = orig, slot, owner, kind, sex, source
        require(originals.setdefault(h, identity) == identity and (h, v) not in seen,
                "conflicting original or duplicate state")
        seen.add((h, v))
        body, item, state, guid, layer, draw, preset, tag, pairs = x["evidence"]
        require(body == ("male" if sex == 1 else "female") and key(item) == h and key(state) == v
                and isinstance(draw, str) and draw.strip(), "observation mismatch")
        mapping = {key(a): key(b, 16) for a, b in pairs}
        require(len(mapping) == len(pairs) and mapping.get(v) == key(guid, 16)
                and orig in mapping and mapping[orig] != mapping[v], "no distinct observed fit")
        family = sex, draw, key(layer), tuple(sorted(mapping.items())), kind, slot
        number = families.setdefault(family, len(families)+1)
        title = x.get("title", "State " + v.upper())
        require(isinstance(title, str) and title == title.strip() and
                re.fullmatch("[a-zA-Z0-9 -]{1,64}", title), "invalid title")
        yield f"{h} {orig} {v} {slot} {owner} {kind} {sex} {int(source=='catalogue')} {number} {title}"


def encode(kind, rows):
    rows = sorted(rows)
    require(len(rows) <= 8192, "too many records")
    data = "".join(row + "\n" for row in rows).encode("ascii")
    checksum = 2166136261
    for byte in data:
        checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    return f"MM1 {VERSION} {BUILD} {kind} {checksum:08x}\n".encode("ascii") + data


def save(root, kind, data):
    require(not any((p / ".git").exists() for p in (root, *root.parents)), "choose a non-Git directory")
    root.mkdir(mode=0o700, parents=True, exist_ok=True)
    target = root / (kind + ".dat")
    with tempfile.NamedTemporaryFile(dir=root, delete=False) as tmp:
        tmp.write(data)
    try:
        os.replace(tmp.name, target)
    finally:
        Path(tmp.name).unlink(missing_ok=True)
    print(kind, data.count(b"\n")-1, "rows")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("observations", type=Path)
    cli.add_argument("--scan", nargs=2, metavar=("ITEMS", "STATS"), type=Path)
    cli.add_argument("--stock", action="append", type=Path, help="resolved variation scan, repeatable")
    cli.add_argument("--out", type=Path)
    args = cli.parse_args()
    doc = json.loads(args.observations.read_text(encoding="utf-8"))
    require(doc["build"] == BUILD, "wrong game build")
    files = {}
    if args.scan:
        require("skin" not in doc, "use either direct samples or a scan")
        doc["skin"] = scan(*args.scan, doc.get("zones", {}))
    if "skin" in doc:
        files["skin"] = encode("skin", colour_rows(doc["skin"]))
    if args.stock:
        require("states" not in doc, "use either direct states or resolved scans")
        doc["states"] = variations(doc, args.stock)
    if "states" in doc:
        files["states"] = encode("states", state_rows(doc["states"]))
    require(files, "no observations supplied")
    for kind, scanned in (("skin", args.scan), ("states", args.stock)):
        if scanned:
            require(files[kind].count(b"\n") > 1, "no usable " + kind + " in scan")
    root = args.out or Path(os.environ["LOCALAPPDATA"]) / "Modmee" / "observations"
    for kind, data in files.items():
        save(root.resolve(), kind, data)


if __name__ == "__main__":
    try:
        main()
    except (KeyError, TypeError, ValueError, OSError, IndexError) as exc:
        raise SystemExit(f"Cannot build observations: {exc}")
