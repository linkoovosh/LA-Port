# SPDX-License-Identifier: GPL-3.0-or-later
"""Build a single offline Windows package from the Release binaries and VISE."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED, ZipInfo
import argparse
import hashlib
import release_pe
import io
import re
import subprocess
import sys

import package_lmb as lmb

ROOT = Path(__file__).resolve().parents[1]
RUNTIME = (*lmb.RUNTIME, "plugins/vise-mnk.asi")
EXE = "Install Modmee.exe"
MANIFEST = "payload/files.sha256"
EDITOR = ("modmee_controls_default.txt", "modmee_controls_default_072b3ff4.txt",
          "modmee_people.txt", "modmee_language.example.tsv", "modmee_language.zh-CN.tsv",
          "modmee_language.ko-KR.tsv", "modmee_src_shape.txt")


def digest(data):
    return hashlib.sha256(data).hexdigest()


def manifest(files):
    return "".join(f"{digest(data)}  {name}\n" for name, data in sorted(files.items())).encode()


def archive(files):
    stream = io.BytesIO()
    with ZipFile(stream, "w") as z:
        for path, data in sorted(files.items()):
            info = ZipInfo(path)
            info.external_attr = 0o100644 << 16
            z.writestr(info, data, compress_type=ZIP_DEFLATED, compresslevel=9)
    return stream.getvalue()


def payload(build, vise):
    data = {}
    with vise.open("rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != lmb.VISE_SHA256:
            raise ValueError("Use the official VISE 0.8.0 Windows runner bundle")
        f.seek(0)
        with ZipFile(f) as z:
            for name in RUNTIME:
                data["runtime/" + name] = z.read(lmb.VISE_ROOT + name)
    for name, dest in lmb.BINARIES.items():
        binary = (build / name).read_bytes()
        offset = int.from_bytes(binary[60:64], "little")
        if binary[:2] != b"MZ" or binary[offset:offset+6] != b"PE\0\0d\x86":
            raise ValueError(f"Missing Windows x64 release binary: {name}")
        release_pe.verify(name, binary)
        data["editor/plugins/" + dest] = binary
    for name in EDITOR:
        data["editor/plugins/" + name] = (ROOT / "plugins" / name).read_bytes()
    for source, dest in lmb.CORE_DATA.items():
        data["editor/plugins/" + dest] = (ROOT / source).read_bytes()
    return data


def preview_files():
    # Check offline fallback before staging or assembly.
    subprocess.run([sys.executable, "-I", "-B", str(ROOT/"tests/preview_retry.py")], check=True)
    names = ["source/src/wardrobe.inc", "source/src/hairfit.inc"]
    names += ["tools/previews/" + f for f in (
        "previews.py", "generate.py", "inputs.py", "install_cards.py", "bundle.py", "decals.py",
        "export.py", "wardrobe.py", "npc.py", "npc_style.py", "tints.py", "serve.mjs",
        "browser_lifecycle.mjs", "render.mjs")]
    return {name: (ROOT/name).read_bytes() for name in names}


def stage(build, vise, folder):
    files = payload(build, vise)
    folder.mkdir(parents=True, exist_ok=False)
    for name, data in files.items():
        target = folder / "payload" / name
        target.parent.mkdir(exist_ok=True, parents=True)
        target.write_bytes(data)
    (folder / MANIFEST).write_bytes(manifest(files))
    previews = preview_files()
    for name, data in previews.items():
        path = folder/"previews"/name
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(data)
    (folder/"previews.sha256").write_bytes(manifest(previews))


def sources():
    if (ROOT / ".git").exists():
        def git(*args):
            return subprocess.check_output(["git", *args], cwd=ROOT)
        if git("status", "--porcelain", "--untracked-files=no"):
            raise ValueError("Build from a clean commit")
        rev = git("rev-parse", "HEAD").decode().strip()
        with ZipFile(io.BytesIO(git("archive", "--format=zip", "HEAD"))) as z:
            files = {n: z.read(n) for n in z.namelist() if not n.endswith("/")}
    else:
        rev = (ROOT / "REVISION.txt").read_text().strip()
        files = {}
        for line in (ROOT / "SOURCE-SHA256.txt").read_text().splitlines():
            sha, name = line.split("  ", 1)
            path = (ROOT / name).resolve()
            if not path.is_relative_to(ROOT) or ":" in name or ".." in name.split("/"):
                raise ValueError("Invalid source path")
            files[name] = path.read_bytes()
            if digest(files[name]) != sha:
                raise ValueError("Modified source: " + name)
    if not re.fullmatch("[0-9a-f]{40}", rev):
        raise ValueError("Invalid source revision")
    return rev, files


def finish(build, vise, folder, output):
    rev, source = sources()
    data = payload(build, vise)
    listing = manifest(data)
    if (folder / MANIFEST).read_bytes() != listing:
        raise ValueError("Payload changed. Stage and compile again")
    for name, content in data.items():
        if (folder / "payload" / name).read_bytes() != content:
            raise ValueError("Payload changed: " + name)
    exe = (folder / EXE).read_bytes()
    if exe[:2] != b"MZ" or listing not in exe:
        raise ValueError("Recompile the installer with this exact payload")
    files = {"payload/" + name: v for name, v in data.items()}
    previews = preview_files()
    if manifest(previews) not in exe or any(source[k] != v for k,v in previews.items()):
        raise ValueError("Preview sources changed. Rebuild the installer")
    files.update({"previews/" + name: v for name,v in previews.items()})
    files.update({EXE: exe, MANIFEST: listing, "START HERE.txt": source["installer/START.txt"],
                  "REVISION.txt": (rev + "\n").encode()})
    for name, raw in source.items():
        if name in ("LICENSE", "NOTICE.md", "NOTICE-worldsmith.md", "NOTICE-wardrobe.md", "NOTICE-Z-ROX.md", "NOTICE-vicecitystudio.md", "NOTICE-vicepeds.md", "NOTICE-villain-wear.md"):
            files["Licenses/" + name] = raw
        if name == "NOTICE-furrvi-viceped.md":
            files["Licenses/" + name] = raw
        if name.startswith(("tools/characters/", "tools/clothing/")) or name in ("tools/TattooStudio.html", "tools/README.md", "tools/prepare_character.py", "tools/material_colours.py"):
            files[name] = raw
    for name in ("EDITOR-GUIDE.md", "NPC-VARIANTS.md", "CHARACTER-SHARING.md", "REBUILD.md", "GARMENT-STUDIO.md"):
        files[name] = source[name]
    files["Modmee-source.zip"] = archive({
        **source, "REVISION.txt": files["REVISION.txt"], "SOURCE-SHA256.txt": manifest(source)})
    files["SHA256SUMS.txt"] = manifest(files)
    result = archive(files)
    with ZipFile(io.BytesIO(result)) as packaged:
        for name, dest in lmb.BINARIES.items():
            release_pe.verify(name, packaged.read("payload/editor/plugins/" + dest))
    with output.open("xb") as f:
        f.write(result)
    print(f"{digest(result)}  {output.name}")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("step", choices=["stage", "finish"])
    cli.add_argument("build", type=Path)
    cli.add_argument("vise", type=Path)
    cli.add_argument("folder", type=Path)
    cli.add_argument("output", nargs="?", type=Path)
    args = cli.parse_args()
    if args.step == "stage" and not args.output:
        stage(args.build, args.vise, args.folder)
    elif args.step == "finish" and args.output:
        finish(args.build, args.vise, args.folder, args.output)
    else:
        cli.error("Specify the output ZIP only for finish")


if __name__ == "__main__":
    main()
