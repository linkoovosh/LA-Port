"""F5 imported characters: list, Remove, Keep, next-start sweep and slot pictures (models/slots.hpp).

Synthetic slots and self-made PNGs in a temporary folder only. No game, network or real slot.
"""
import os, struct, subprocess, sys, tempfile, zlib
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]


def png(w, h, pixel):
    raw = b''.join(b'\0' + bytes(c for x in range(w) for c in pixel(x, y)) for y in range(h))

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


def fixtures(base):
    base.mkdir()
    # Left half opaque red, right half blue at half cover: premultiplied 0xffff0000 and 0x80000080 after scaling.
    (base / 'half.png').write_bytes(png(300, 150, lambda x, y: (255, 0, 0, 255) if x < 150 else (0, 0, 255, 128)))
    (base / 'tall.png').write_bytes(png(10, 20, lambda x, y: (10, 200, 30, 255)))
    (base / 'bad.png').write_bytes(b'\x89PNG\r\n\x1a\n' + bytes(40))


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        fixtures(folder / 'fixtures')
        subprocess.run([os.environ.get('CXX', 'clang++'), '-std=c++20', '-O0', '-pthread', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=all', '-Isource/src', 'tests/model_slots.cpp', '-o', folder / 'check'],
                       cwd=ROOT, check=True)
        subprocess.run([folder / 'check', folder / 'fixtures'], cwd=folder, check=True)
