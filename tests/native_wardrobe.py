"""Run the GTA wardrobe action against in-memory collections only."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as temp:
    binary = Path(temp) / "wardrobe"
    subprocess.run(["c++", "-std=c++20", "-I", root/"source/src",
                    root/"tests/native_wardrobe.cpp", "-o", binary], check=True)
    subprocess.run([binary], check=True)
