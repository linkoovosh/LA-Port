# SPDX-License-Identifier: GPL-3.0-or-later
"""Write garment defaults to wardrobe.inc from a local catalogue export.

JSON maps a piece ID to [cut ID, cut styles, colour styles]. IDs are hex
strings, style lists are space-separated hex strings in catalogue order.
Use an empty string when a colour inherits its cut's styles. No models,
textures, pointers or saved outfits are needed.
"""
import argparse
import json
from pathlib import Path
import re

BASE = 0x44E21C90
PIECE = re.compile(r"(\{0x([0-9A-F]{8})U, (\d+), \d+, \d+, \d+)(?:, 0x[0-9A-F]{8}U)?\}")


def defaults(data):
    choices, preferred = {}, {}
    for key, (cut, parent, child) in data.items():
        allowed = [int(s, 16) for s in parent.split()]
        order = [int(s, 16) for s in child.split()] or allowed
        shared = [s for s in order if s and s in allowed]
        if not shared or BASE in shared:
            continue
        if child:
            preferred.setdefault(cut, set()).add(shared[0])
        choices[int(key, 16)] = (cut, shared[0], bool(child))
    # When a colour only inherits the cut, use its siblings' order if
    # unanimous. Open and tied shirts can list different styles first.
    result = {}
    for piece, (cut, first, explicit) in choices.items():
        siblings = preferred.get(cut, set())
        result[piece] = next(iter(siblings)) if not explicit and len(siblings) == 1 else first
    return result


def update(source, data):
    styles = defaults(data)
    def row(m):
        h, kind = int(m[2], 16), int(m[3])
        style = styles.get(h) if kind <= 16 or 26 <= kind <= 29 else None
        if style and not 0 < style <= 0xffffffff:
            raise ValueError("Invalid garment style")
        return m[1] + (f", 0x{style:08X}U" if style else "") + "}"
    return PIECE.sub(row, source)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("catalogue", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    src = Path(__file__).resolve().parents[1] / "source/src/wardrobe.inc"
    with args.output.open("x", encoding="utf-8") as out:
        out.write(update(src.read_text(encoding="utf-8"), json.loads(args.catalogue.read_text())))
