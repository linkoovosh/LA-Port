"""The converter converts and nothing else; every program says who it is.

Until 0.42.3 one hidden program did both: it converted clothes and it held the Sketchfab search, the sign-in window, a
local web server and access to Windows' store of passwords. It was the one file of the package that virus scanners named.
Now modmee_garment.exe has no network code, and modmee_online.exe holds what F5 -> Models needs, without the parts no
public build can use.

  python -B tests/program_parts.py                   what the build puts together (offline)
  python -B tests/program_parts.py out/Release       the built Windows files: functions they import, version, manifest
"""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT/"source/src"
sys.path.insert(0, str(ROOT/"tools"))
import release_pe

NOT_CODE = re.compile(r'//[^\n]*|/\*(?:.|\n)*?\*/')
NETWORK = re.compile(r"\b(?:WinHttp\w+|Internet(?:Open|Connect)\w*|URLDownload\w*|WSAStartup|socket\s*\(|Cred(?:Read|Write|Delete)\w*|BCryptGenRandom|"
                     r"ShellExecute\w*|CreateCoreWebView2\w*|ICoreWebView2\w*)|<(?:winhttp|wininet|winsock2?|ws2tcpip|wincred|shellapi|WebView2)\.h>")


def closure(*names):
    """the files a program is made of: its sources and every project file they include"""
    todo, seen = [SRC/n for n in names], {}
    while todo:
        path = todo.pop().resolve()
        if path in seen:
            continue
        seen[path] = text = NOT_CODE.sub(" ", path.read_text(encoding="utf-8"))
        for name in re.findall(r'^\s*#\s*include\s+"([^"]+)"', text, re.M):
            found = [p for p in (path.parent/name, SRC/name) if p.is_file()]
            assert found, f"{path.name} includes {name}"
            todo.append(found[0])
    return seen


cmake = re.sub(r"#[^\n]*", "", (ROOT/"source/CMakeLists.txt").read_text(encoding="utf-8"))
targets = {name: files.split() for name, files in re.findall(r"add_(?:executable|library)\((\w+)\s+([^)]*)\)", cmake)}


def sources(target):
    return [f.removeprefix("src/") for f in targets[target] if f.startswith("src/")]


converter = closure(*sources("modmee_garment"))
found = {f"{p.name}: {m.group(0)}" for p, text in converter.items() for m in NETWORK.finditer(text)}
assert not found, "the converter holds network, sign-in or password code: " + ", ".join(sorted(found))
for words in re.findall(r"target_(?:link_libraries|include_directories)\(modmee_garment\s+([^)]*)\)", cmake):
    assert "WEBVIEW2" not in words and "winhttp" not in words, "the converter is linked with " + words
print(f"PASS the converter: {len(converter)} source files, no network, sign-in window, local server, password store or browser start")

# The online part has everything F5 -> Models asks for, and F5 starts it for just that.
online = closure(*sources("modmee_online"))
text = "\n".join(online.values())
for mode in ("login", "session", "logout", "search", "load"):
    assert f'mode=="{mode}"' in text, "the online program lost " + mode
studio = (SRC/"garment_studio.inc").read_text(encoding="utf-8")
assert 'online = !args.empty() && args[0] == "models"' in studio and "exe_path(online)" in studio
# Signing in through the player's own browser needs an app registration, and no public build has one.
assert re.search(r"constexpr bool AppSignIn\s*=\s*registration\(false\)\.enabled\(\)\s*\|\|\s*registration\(true\)\.enabled\(\);", text)
print("PASS F5 starts modmee_online.exe for search, sign-in, session, sign-out and download, modmee_garment.exe for the rest")

named = dict(re.findall(r'modmee_identity\((\w+)\s+(\S+)\s+"[^"]+"\)', cmake))
assert set(named.values()) == set(release_pe.EXPORTS), named
rc = (ROOT/"source/res/version.rc.in").read_text(encoding="utf-8")
for part in ("GPL-3.0-or-later", "https://github.com/Modmee/modmee-character-editor", "@MODMEE_VERSION@", "@FILE@", f'"{release_pe.PRODUCT}"'):
    assert part in rc, part
assert "src/plugin.cpp core_version" in cmake and not re.search(r"\d+\.\d+\.\d+", rc), "the version has one place: CORE_VERSION"
print("PASS every program and library carries product, version, licence and address, the version from CORE_VERSION")

if len(sys.argv) > 1:
    for name in sorted(release_pe.EXPORTS):
        data = (Path(sys.argv[1])/name).read_bytes()
        libraries = release_pe.verify(name, data)
        if name in release_pe.PROGRAMS:
            assert data.count(b'level="asInvoker"')+data.count(b"level='asInvoker'") == 1, name+": manifest"
            assert b"requireAdministrator" not in data and b"highestAvailable" not in data, name
        for text in (data, data[0::2], data[1::2]):      # as it is, and both ways UTF-16 text can lie
            m = re.search(rb"[A-Za-z]:\\(?:Users|s6)\\|/home/|\.pdb\0", text, re.I)
            assert not m, f"{name}: a private path, {text[max(0, m.start()-20):m.end()+60]!r}"
        print(f"PASS {name}: {', '.join(libraries)}")
