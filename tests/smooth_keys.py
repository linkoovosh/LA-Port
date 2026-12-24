"""Every switch of 0.42.3's smoothness work can be found and does something.

Each key of SMOOTH_KEYS has to stand in Config with the default the settings file is written with, in the text of
modmee.ini, in the README's table, and has to be asked for somewhere in the code: no key without code behind it.
"""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
plugin = (root / "source/src/plugin.cpp").read_text()
readme = (root / "README.md").read_text()
assert "constexpr SmoothKey SMOOTH_KEYS[]" in plugin, "0.42.2 has no switches against long pictures"
table = plugin[plugin.index("constexpr SmoothKey SMOOTH_KEYS[]"):]
table = table[:table.index("\n};")]
keys = re.findall(r'\{"(\w+)", &Config::(\w+), "([^"]+)"\}', table)
config = plugin[plugin.index("struct Config {"):plugin.index("struct SmoothKey {")]
ini = plugin[plugin.index("const char* DEFAULT_INI ="):]
ini = ini[:ini.index(";\n")]
code = "\n".join(p.read_text(errors="replace") for p in sorted((root / "source/src").rglob("*")) if p.suffix in (".inc", ".cpp", ".hpp"))
assert len(keys) >= 11 and len({k for k, _, _ in keys}) == len(keys)
for key, field, what in keys:
    assert key == field, f"{key}: the key and the field have one name"
    default = re.search(rf"\b{key} = (true|false)\b", config)
    assert default, f"{key}: no such field in Config"
    line = re.search(rf'"{key}=([01])\\n"', ini)
    assert line, f"{key}: not in the settings file Modmee writes"
    assert (line[1] == "1") == (default[1] == "true"), f"{key}: the settings file says {line[1]}, the code starts with {default[1]}"
    row = re.search(rf"^\| `{key}` \| ([01]) \(the default; new in 0\.42\.3\): (.+) \|$", readme, re.M)
    assert row, f"{key}: no row in the README's table"
    assert row[1] == line[1] and "0 = " in row[2], f"{key}: the README has to say what 0 does"
    used = len(re.findall(rf"\b(?:g_cfg|c)\.{key}\b", code))  # (c = the settings just read, fast_checks)
    assert used, f"{key}: nothing in the code asks for it"
    if "GUESS" in what:
        assert "Not tried in the game yet" in row[2], f"{key}: a guess is called one"
assert "panel_surface" not in code + readme
print(f"PASS {len(keys)} switches: field, settings file, README and code")
