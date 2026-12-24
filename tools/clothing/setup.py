# SPDX-License-Identifier: GPL-3.0-or-later
"""Install the optional converter next to modmee.asi. Leaves existing installs alone."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import venv


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--plugins', type=Path, required=True, help='Folder containing modmee.asi')
    parser.add_argument('--game', type=Path, required=True, help='Game data folder containing packs.rpf')
    parser.add_argument('--vicerpf', type=Path, required=True, help='Path to a compatible vicerpf.exe')
    parser.add_argument('--wheelhouse', type=Path, help='Offline folder with all required wheels')
    args = parser.parse_args()
    if os.name != 'nt' or sys.version_info < (3, 11) or sys.maxsize < 2**32:
        parser.error('Use 64-bit Python 3.11 or newer on Windows.')
    for f in (args.plugins/'modmee.asi', args.game/'packs.rpf', args.vicerpf):
        if not f.is_file():
            parser.error(f'Missing file {f}')
    root = args.plugins.resolve()/'modmee_conv'
    if os.path.lexists(root):
        parser.error(f'{root} already exists. Move it aside before setting up a new copy.')
    root.mkdir()
    app = root/'app'
    shutil.copytree(Path(__file__).resolve().parent/'app', app,
                    ignore=shutil.ignore_patterns('__pycache__', '*.pyc'))
    (root/'kit').mkdir()
    shutil.copyfile(app/'additem-hosts.txt', root/'kit/additem-hosts.txt')
    (root/'bin').mkdir()
    shutil.copyfile(args.vicerpf, root/'bin/vicerpf.exe')
    env = root/'.venv'
    venv.create(env, with_pip=True)
    py = [str(env/'Scripts/python.exe'), '-IB', '-X', 'utf8']
    index = ['--no-index', '--find-links', str(args.wheelhouse.resolve())] if args.wheelhouse else []
    subprocess.run(py + ['-m', 'pip', 'install', '--only-binary=:all:', *index,
                         'numpy>=2,<3', 'scipy>=1.13,<2', 'trimesh>=4,<6'], check=True)
    subprocess.run(py + [str(app/'tools/autofit.py'), '--help'], check=True, stdout=subprocess.DEVNULL)
    subprocess.run(py + [str(app/'conv.py'), '--setup', '--game', str(args.game.resolve())], check=True)
    subprocess.run(py + ['-c', 'import runpy,sys; d=runpy.run_path(sys.argv[1]); '
                          'sys.exit(0 if d["fitsrc_ok"](sys.argv[2]) else 1)',
                          str(app/'conv.py'), str(root/'fitsrc')], check=True)
    (root/'ready.txt').write_text('Modmee AutoFit 0.38.0\n', encoding='ascii')
    print('Ready. Open F5 > Clothes > Import clothing.')


if __name__ == '__main__':
    main()
