"""Replay the sculptor, face backend and real refresh selection against independent layouts."""
from pathlib import Path
import subprocess
import tempfile

here = Path(__file__).resolve().parent
src = here.parent / "source/src"
mesh = (src / "facemesh.inc").read_text()
sculpt = (src / "sculpt.inc").read_text()

def part(s, left, right):
    start = s.index(left)
    return s[start:s.index(right, start)]

with tempfile.TemporaryDirectory() as work:
    temp = Path(work)
    (temp / "mesh.inc").write_text(
        part(mesh, 'struct FmHead {', 'bool fm_read(') +
        part(mesh, 'void fm_dec(', '// the blob still') +
        'bool fm_head_there(const FmHead& h);\n' +
        part(mesh, 'bool fm_holds(', '#include "face_display.inc"'))
    (temp / "slider.inc").write_text(
        part(sculpt, 'enum { FS_SW', 'bool g_fs_dirty') +
        part(sculpt, 'float fs_ss(', 'bool fs_any()'))
    exe = temp / "display"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all", "-I", str(src), "-I", str(temp),
                    str(here / "face_refresh.cpp"), "-o", str(exe)], check=True)
    subprocess.run([exe, here / "face_layouts.txt"], check=True)
