"""Build an LMB-root test ZIP without changing an installation."""
import argparse
import hashlib
import release_pe
from pathlib import Path
import zipfile

# Official Windows runner bundle, https://github.com/letilav0/VISE/releases/tag/v0.8.0
VISE_SHA256 = "307b6ffc63b6cdb5e80cef568051075104ba65164b2d52c5b6fd64345b084982"
VISE_ROOT = "VISE-Runner-Bundle-0.8.0-windows-x64/"
# LMB has its own bootstrap, input, configuration and scripts.
RUNTIME = (
    "vise_core.dll", "vise-bundle.json", "ViceHook.dll",
    "licenses/VISE.txt", "licenses/Luau.txt", "licenses/vicehook.txt",
    "profiles/1.0.2.1.json", "profiles/natives.1.0.2.1.json",
    "plugins/vise-menu.asi", "plugins/vise-vfs.asi", "plugins/vise-luau.asi",
)
ROOT = Path(__file__).resolve().parents[1]
BINARIES = {
    "modmee.asi": "modmee.asi",
    "modmee_core.dll": "modmee_core/modmee_core.dll",
    "character.bin": "modmee_core/character.bin",
    "modmee_garment.exe": "modmee_core/modmee_garment.exe",
    "modmee_online.exe": "modmee_core/modmee_online.exe",
}
# Shipped data beside the core: Garment Studio's list of spare host slots (names and hashes, no game data).
CORE_DATA = {"tools/clothing/app/additem-hosts.txt": "modmee_core/additem-hosts.txt"}


def package(build, output, vise=None):
    payload = {}
    if vise:
        with vise.open("rb") as f:
            if hashlib.file_digest(f, "sha256").hexdigest() != VISE_SHA256:
                raise ValueError("Expected the unmodified VISE 0.8.0 Windows runner bundle")
            f.seek(0)
            with zipfile.ZipFile(f) as bundle:
                for path in RUNTIME:
                    payload[path] = bundle.read(VISE_ROOT + path)
    for name, dest in BINARIES.items():
        data = (build / name).read_bytes()
        if data[:2] != b"MZ":
            raise ValueError(f"Missing Windows build for {name}")
        release_pe.verify(name, data)
        payload["plugins/" + dest] = data
    for source, dest in CORE_DATA.items():
        payload["plugins/" + dest] = (ROOT / source).read_bytes()
    # Only shipped data. Never include personal settings, models or saves.
    for pattern in ("modmee_controls_default*.txt", "modmee_people.txt",
                    "modmee_language*.tsv", "modmee_src_shape.txt"):
        for path in sorted((ROOT / "plugins").glob(pattern)):
            payload["plugins/" + path.name] = path.read_bytes()
    with zipfile.ZipFile(output, "x", zipfile.ZIP_DEFLATED) as archive:
        for name, data in payload.items():
            archive.writestr("bin/vise/" + name, data)
        for name in ("EDITOR-GUIDE.md", "NPC-VARIANTS.md", "CHARACTER-SHARING.md", "README.md", "REBUILD.md", "LICENSE", "NOTICE.md",
                     "NOTICE-Z-ROX.md", "NOTICE-worldsmith.md", "NOTICE-wardrobe.md", "NOTICE-vicecitystudio.md", "NOTICE-vicepeds.md", "NOTICE-villain-wear.md", "GARMENT-STUDIO.md"):
            archive.write(ROOT / name, "Modmee-docs/" + name)
        archive.write(ROOT / "NOTICE-furrvi-viceped.md", "Modmee-docs/NOTICE-furrvi-viceped.md")
        archive.writestr("Modmee-docs/SHA256SUMS.txt", "".join(
            f"{hashlib.sha256(data).hexdigest()}  bin/vise/{name}\n"
            for name, data in payload.items()))
    with zipfile.ZipFile(output) as archive:
        for name, dest in BINARIES.items():
            release_pe.verify(name, archive.read("bin/vise/plugins/" + dest))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="CMake Release directory")
    parser.add_argument("output", type=Path, help="New output ZIP")
    parser.add_argument("--vise", type=Path, help="Include the VISE 0.8.0 runtime from its official Windows ZIP")
    args = parser.parse_args()
    package(args.build, args.output, args.vise)
