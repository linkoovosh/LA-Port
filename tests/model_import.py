"""Exercise production character code under a synthetic host, without game assets."""
from pathlib import Path
import subprocess
import tempfile

tests = Path(__file__).resolve().parent
src = tests.parent / "source/src"
chars = src / "characters"


def section(text, start, end):
    pos = text.index(start)
    return text[pos:text.index(end, pos)]


def harness(name):
    text = (tests / f"model_{name}.cpp").read_text()
    if name == "stream":
        pose = (chars / "model_pose.inc").read_text()
        return text.replace("// MODEL_STREAM", section(pose, "// A source callback", "// The garment source"))
    if name == "preview":
        trial = (chars / "single.inc").read_text()
        module = (chars / "module.inc").read_text()
        for tag, value in {
            "PARK": section(trial,"waitingAssets && initial && !actor","{"),
            "RESUME": section(module,"trial.phase==held && trial.parked","{"),
            "EARLY": section(module,"aborting && trial.phase==start",";") + ")",
            "PAUSE": section(trial,"if(!success && phase==start","if(!success){"),
            "KEEP": section(trial, "interrupted && !aborted12", "{"),
            "UNEQUIPPED": section(trial, "beforeEquip && !uncertain", "{"),
            "RETRY": section(module, "trial.phase==held && trial.canReplay", "{"),
            "STOP": section(trial, "interrupted=phase==", "\n"),
            "FRAMES": section(trial, "if(announced ||", "\n    }\n};"),
        }.items():
            text = text.replace(f"/*{tag}*/", value)
    return text


with tempfile.TemporaryDirectory() as d:
    for test in ("preview", "motion", "stream", "visual", "gait", "garment"):
        exe = Path(d) / test
        subprocess.run(["clang++", "-std=c++20", "-O1", "-I", src, "-I", tests, "-x", "c++",
                        "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                        "-pthread", "-", "-o", exe], input=harness(test).encode(), check=True)
        subprocess.run([exe], check=True)
