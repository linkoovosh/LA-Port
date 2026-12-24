"""Names that Microsoft's Windows headers define as macros: a variable of that name builds everywhere but in the release.

rpcndr.h (it comes in with wincodec.h, shlobj.h and many others) says "#define small char", so "Picture small;" stops
the Windows build. The MinGW headers define it only for resource scripts, so no compile check outside Windows shows it.
Read are all files the Windows build compiles: source/src, the tests named in CMakeLists.txt and what these include."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
NAMES = ("small", "hyper", "near", "far", "interface", "pascal", "cdecl")
NOT_CODE = re.compile(r'R"(\w*)\((?:.|\n)*?\)\1"|"(?:\\.|[^"\\\n])*"|(?<![0-9A-Fa-f])\'(?:\\.|[^\'\\\n])+\'|//[^\n]*|/\*(?:.|\n)*?\*/')
WORD = re.compile(r"(?<![\w$])(?:" + "|".join(NAMES) + r")(?![\w$])")


def clashes(text):
    """(line, name) of every use outside comments and texts"""
    code = NOT_CODE.sub(lambda m: "\n" * m.group(0).count("\n") + " ", text)
    return [(code.count("\n", 0, m.start()) + 1, m.group(0)) for m in WORD.finditer(code)]


# the check itself: it must see the forms that broke, and nothing in comments, texts, longer names and digit separators
assert clashes("image::Picture small;\nx = &small;\np.near(1);") == [(1, "small"), (2, "small"), (3, "near")]
assert clashes("/* small\n far */ a.smallest = far_off; // near\nb = \"small \\\" far\"; c = R\"(near)\"; d = 1'000; e = 'n';") == []
assert clashes("n = 1'000; int far = 2'000;") == [(1, "far")]

files = [p for p in (ROOT / "source/src").rglob("*") if p.suffix in (".cpp", ".hpp", ".inc", ".h")]
todo = [ROOT / "tests" / name for name in re.findall(r"\.\./tests/([\w.-]+)", (ROOT / "source/CMakeLists.txt").read_text(encoding="utf-8"))]
assert len(files) > 100 and len(todo) >= 7, "the list of files the Windows build compiles"
while todo:
    p = todo.pop()
    if p not in files:
        files.append(p)
        todo += [q for name in re.findall(r'^\s*#\s*include\s+"([^"]+)"', p.read_text(encoding="utf-8"), re.M) if (q := p.parent / name).is_file()]
bad = [f"{p.relative_to(ROOT)}:{line}: {name}" for p in sorted(files) for line, name in clashes(p.read_text(encoding="utf-8", errors="replace"))]
assert not bad, "Windows headers define these names as macros, choose others:\n" + "\n".join(bad)
print(f"PASS names of the Windows headers: {len(files)} files, none uses {', '.join(NAMES)}")
