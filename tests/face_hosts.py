"""Real Vodka builds through the face display resolver: 0.7.7 and 0.8.1 must resolve to the combined range update.

tests/face_hosts.txt holds bytes of the official vodka.exe builds (written by tests/_face_hosts_fixture.py from the
github.com/skuza-oss/vodka release zips). They are data for the C++ doubles of safe_read and VirtualQuery; nothing
from them is executed.
"""
from pathlib import Path
import subprocess
import tempfile

here = Path(__file__).resolve().parent
src = here.parent / "source/src"
fixture = here / "face_hosts.txt"
labels = [line.split()[1] for line in fixture.read_text().splitlines() if line.startswith("host ")]
assert {"0.7.7", "0.8.1"} <= set(labels), labels

with tempfile.TemporaryDirectory() as work:
    exe = Path(work) / "face_hosts"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-I", str(src), str(here / "face_hosts.cpp"), "-o", str(exe)], check=True)
    for label in labels:
        subprocess.run([str(exe), str(fixture), label], check=True)
print(f"PASS face display resolver on {len(labels)} real Vodka builds: {', '.join(labels)}")
