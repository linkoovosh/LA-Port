"""Generate an editor-only LMB package from a synthetic Release directory."""
from pathlib import Path
import hashlib
import sys
import tempfile
import zipfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
import package_lmb as lmb

from _pe_fixture import image

with tempfile.TemporaryDirectory() as tmp:
    build = Path(tmp)
    for name in lmb.BINARIES:
        (build/name).write_bytes(image(name))
    (build/"modmee_character_2.asi").write_bytes(b"private")
    (build/"modmee.ini").write_bytes(b"user settings")
    output = build/"lmb.zip"
    lmb.package(build, output)
    with zipfile.ZipFile(output) as z:
        assert z.read("Modmee-docs/NOTICE-worldsmith.md") == (root/"NOTICE-worldsmith.md").read_bytes()
        assert b"worldsmith by worldsmithh" in z.read("Modmee-docs/EDITOR-GUIDE.md")
        members = {name for name in z.namelist() if not name.startswith("Modmee-docs/")}
        expected = set(lmb.BINARIES.values()) | set(lmb.CORE_DATA.values()) | {p.name for p in (root/"plugins").iterdir()
                                                if p.name.startswith("modmee_") and p.suffix in (".txt", ".tsv")
                                                and p.name.startswith(("modmee_controls_default", "modmee_people",
                                                                       "modmee_language", "modmee_src_shape"))}
        assert z.read("bin/vise/plugins/modmee_core/additem-hosts.txt") == (root/"tools/clothing/app/additem-hosts.txt").read_bytes()
        assert z.read("Modmee-docs/NOTICE-vicecitystudio.md") == (root/"NOTICE-vicecitystudio.md").read_bytes()
        assert z.read("Modmee-docs/NOTICE-vicepeds.md") == (root/"NOTICE-vicepeds.md").read_bytes()
        assert members == {"bin/vise/plugins/"+name for name in expected}
        assert z.read("Modmee-docs/NOTICE-furrvi-viceped.md") == (root/"NOTICE-furrvi-viceped.md").read_bytes()
        for line in z.read("Modmee-docs/SHA256SUMS.txt").decode().splitlines():
            digest, name = line.split("  ")
            assert hashlib.sha256(z.read(name)).hexdigest() == digest
            members.remove(name)
        assert not members
    for name in lmb.RUNTIME:
        assert not name.endswith((".ini", ".ps1", "xinput1_4.dll", "vise-mnk.asi"))
    try:
        lmb.package(build, build/"bad.zip", output)
    except ValueError:
        assert not (build/"bad.zip").exists()
    else:
        raise AssertionError("Unexpected VISE bundle accepted")
print("PASS LMB root layout, checksums, private slot exclusion, settings preservation and VISE package validation")
