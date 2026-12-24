from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

root=Path(__file__).resolve().parents[1]
with TemporaryDirectory() as d:
    exe=Path(d)/'ink-host'
    subprocess.run(['c++','-std=c++20','-O1','-I',root/'source/src',root/'tests/ink_pair_host.cpp','-o',exe],check=True)
    subprocess.run([exe],check=True)
