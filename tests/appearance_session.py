"""Exercise script-thread preview ownership and renderer boundaries offline."""
from pathlib import Path
import shutil
import subprocess
import tempfile

here = Path(__file__).resolve()
src = here.parents[1] / 'source/src'
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / 'replay'
    subprocess.run([shutil.which('clang++') or 'g++', '-std=c++20', '-O1',
                    '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', src, here.with_suffix('.cpp'), '-o', exe], check=True)
    subprocess.run([exe], check=True)
