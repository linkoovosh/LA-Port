# SPDX-License-Identifier: GPL-3.0-or-later
"""The players' package: python tools/linkoarts_package.py <folder with the built modmee.asi and modmee_core.dll> <zip>
Everything in it is built from this source or lies in it as text: no installer, no script, no program."""
import sys, zipfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent


def files(built):
    yield 'plugins/modmee.asi', built / 'modmee.asi'
    yield 'plugins/modmee_core/modmee_core.dll', built / 'modmee_core.dll'
    yield 'plugins/modmee_core/NOTICE-LinkoArts.md', ROOT / 'NOTICE-LinkoArts.md'
    for name in ('linkoarts_names.ru.tsv', 'modmee_language.ko-KR.tsv', 'modmee_language.zh-CN.tsv'):
        yield 'plugins/' + name, ROOT / 'plugins' / name
    yield 'LICENSE', ROOT / 'LICENSE'
    for notice in sorted(ROOT.glob('NOTICE*.md')):
        yield notice.name, notice


def main(built, out):
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
        for name, path in files(Path(built)):
            data = path.read_bytes()
            assert data, path
            entry = zipfile.ZipInfo(name, (2026, 12, 25, 0, 0, 0))
            entry.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(entry, data)
            print(len(data), name)


if __name__ == '__main__':
    main(*sys.argv[1:])
