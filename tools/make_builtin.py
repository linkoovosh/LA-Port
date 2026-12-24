#!/usr/bin/env python3
"""Write source/src/builtin_lists.inc: the lists of plugins/ that the mod also carries inside itself.

Some launchers copy only the program files of a mod. Without modmee_people.txt nobody can be picked, and without the
modmee_controls_default files there are no body sliders (#109). The files beside modmee.asi still come first.
Run it after a change to one of the lists:  python3 tools/make_builtin.py
"""
from pathlib import Path

LISTS = (("BUILTIN_PEOPLE", "modmee_people.txt"),
         ("BUILTIN_CONTROLS_LUCIA", "modmee_controls_default.txt"),
         ("BUILTIN_CONTROLS_JASON", "modmee_controls_default_072b3ff4.txt"))


def literal(line):
    out = ""
    for byte in line.encode("utf-8"):
        char = chr(byte)
        out += "\\" + char if char in '"\\' else char if 32 <= byte < 127 and char != "?" else f"\\{byte:03o}"
    return f'"{out}"'


def text(plugins):
    parts = ["// Made by tools/make_builtin.py from the lists in plugins/. Do not edit it by hand.\n"]
    for name, file in LISTS:
        lines = [l.strip() for l in (plugins / file).read_text(encoding="utf-8").splitlines()]
        lines = [l for l in lines if l and l[0] not in "#;"]
        assert lines, file
        parts.append(f"const char* const {name}[] = {{  // {file}\n" + "".join(f"    {literal(l)},\n" for l in lines) + "};\n")
    return "".join(parts)


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    (root / "source/src/builtin_lists.inc").write_text(text(root / "plugins"), encoding="ascii", newline="\n")
