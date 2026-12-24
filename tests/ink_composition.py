from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys

root=Path(__file__).resolve().parents[1]
with TemporaryDirectory() as d:
    exe=Path(d)/'ink-composition'
    subprocess.run(['c++','-std=c++20','-O2','-I',root/'source/src',root/'tests/ink_composition.cpp','-o',exe],check=True)
    subprocess.run([exe,*sys.argv[1:]],check=True)
