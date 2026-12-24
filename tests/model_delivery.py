"""Sketchfab download answers and glTF archives (F5 Models import).

Answer shapes are the ones measured 12-19 (documented API and the signed-in site), with made-up addresses and
sizes: no real address, signature or account. Archives are made here from a self-made GLB. No network, game or
credentials.
"""
import json, os, struct, subprocess, sys, tempfile, urllib.parse, warnings, zipfile
from pathlib import Path
from _garment_fixtures import rigged_shirt_glb, jpeg
ROOT = Path(__file__).resolve().parents[1]


def split(glb):
    n = struct.unpack_from('<I', glb, 12)[0]
    doc = json.loads(glb[20:20 + n])
    m = struct.unpack_from('<I', glb, 20 + n)[0]
    return doc, bytes(glb[28 + n:28 + n + m][:doc['buffers'][0]['byteLength']])


def join(doc, data):
    doc = dict(doc, buffers=[dict(byteLength=len(data))])
    js = json.dumps(doc, separators=(',', ':')).encode()
    js += b' ' * (-len(js) % 4)
    bn = data + b'\0' * (-len(data) % 4)
    total = 12 + 8 + len(js) + 8 + len(bn)
    return struct.pack('<4sII', b'glTF', 2, total) + struct.pack('<I4s', len(js), b'JSON') + js + struct.pack('<I4s', len(bn), b'BIN\0') + bn


def original():
    """The rigged shirt with a second, JPEG texture on the sleeves: PNG and JPEG both travel through the archive."""
    doc, data = split(rigged_shirt_glb())
    data = bytearray(data)
    while len(data) % 4:
        data.append(0)
    w = h = 16
    rgb = bytes(c for y in range(h) for x in range(w) for c in ((200, 30, 40) if x < 8 else (20, 90, 210)))
    pic = jpeg(w, h, rgb)
    doc['bufferViews'].append(dict(buffer=0, byteOffset=len(data), byteLength=len(pic)))
    data += pic
    doc['images'].append(dict(bufferView=len(doc['bufferViews']) - 1, mimeType='image/jpeg'))
    doc['textures'].append(dict(source=len(doc['images']) - 1))
    sleeves = next(m for m in doc['materials'] if m['name'] == 'Sleeves')
    sleeves['pbrMetallicRoughness']['baseColorTexture'] = dict(index=len(doc['textures']) - 1)
    return join(doc, bytes(data))


def scene_files(glb, folder='', names=('textures/Shirt Print.png', 'textures/sleeve_baseColor.jpeg'), two_buffers=False, dot=False):
    """A Sketchfab-style archive's files: scene.gltf, scene.bin (or two .bin files) and textures by relative URI."""
    doc, data = split(glb)
    files = {}
    for i, image in enumerate(doc['images']):
        view = doc['bufferViews'][image.pop('bufferView')]
        image.pop('mimeType')
        at = view.get('byteOffset', 0)
        files[folder + names[i]] = data[at:at + view['byteLength']]
        image['uri'] = ('./' if dot else '') + urllib.parse.quote(names[i])
    if two_buffers:
        starts = sorted(v.get('byteOffset', 0) for v in doc['bufferViews'])
        cut = starts[len(starts) // 2]
        assert cut % 4 == 0 and cut > 0
        for v in doc['bufferViews']:
            if v.get('byteOffset', 0) >= cut:
                v['buffer'] = 1
                v['byteOffset'] = v.get('byteOffset', 0) - cut
        doc['buffers'] = [dict(uri='part%201.bin', byteLength=cut), dict(uri='sub/part2.bin', byteLength=len(data) - cut)]
        files[folder + 'part 1.bin'] = data[:cut]
        files[folder + 'sub/part2.bin'] = data[cut:]
    else:
        doc['buffers'] = [dict(uri='scene.bin', byteLength=len(data))]
        files[folder + 'scene.bin'] = data
    files[folder + 'scene.gltf'] = json.dumps(doc, indent=2).encode()
    files[folder + 'license.txt'] = b'Synthetic test model. No licence needed.\n'
    return files, doc


def make_zip(files, method=zipfile.ZIP_DEFLATED):
    out = tempfile.SpooledTemporaryFile()
    with warnings.catch_warnings():
        warnings.simplefilter('ignore')  # duplicate names on purpose
        with zipfile.ZipFile(out, 'w', method) as z:
            for name, data in files.items() if isinstance(files, dict) else files:
                z.writestr(zipfile.ZipInfo(name, (2026, 12, 19, 2, 10, 0)), data, compress_type=method)
    out.seek(0)
    return out.read()


def central(z, name):
    """Offset of the central directory record of one name."""
    end = z.rindex(b'PK\5\6')
    count, size, first = struct.unpack_from('<HII', z, end + 10)
    at = first
    for _ in range(count):
        assert z[at:at + 4] == b'PK\1\2'
        n, x, c = struct.unpack_from('<HHH', z, at + 28)
        if z[at + 46:at + 46 + n].decode() == name:
            return at
        at += 46 + n + x + c
    raise KeyError(name)


def patch(z, at, fmt, value):
    z = bytearray(z)
    struct.pack_into(fmt, z, at, value)
    return bytes(z)


def fixtures(base):
    base.mkdir()
    glb = original()
    (base / 'original.glb').write_bytes(glb)
    files, doc = scene_files(glb)
    good = make_zip(files)
    (base / 'good-deflate.zip').write_bytes(good)
    (base / 'good-stored.zip').write_bytes(make_zip(files, zipfile.ZIP_STORED))
    (base / 'good-folder.zip').write_bytes(make_zip([('Blue shirt/', b'')] + list(scene_files(glb, folder='Blue shirt/', dot=True)[0].items())))
    (base / 'good-two-buffers.zip').write_bytes(make_zip(scene_files(glb, two_buffers=True)[0]))

    def variant(name, change):
        d = json.loads(json.dumps(doc))
        change(d)
        f = dict(files)
        f['scene.gltf'] = json.dumps(d).encode()
        (base / name).write_bytes(make_zip(f))

    def uri(kind, value):
        def change(d):
            d[kind][0]['uri'] = value
        return change
    bad = {
        'escape.zip': uri('buffers', '../scene.bin'),
        'escape-encoded.zip': uri('buffers', '%2e%2e/scene.bin'),
        'absolute.zip': uri('buffers', '/scene.bin'),
        'backslash.zip': uri('images', 'textures\\Shirt Print.png'),
        'backslash-encoded.zip': uri('images', 'textures%5cShirt%20Print.png'),
        'drive.zip': uri('buffers', 'C:/scene.bin'),
        'data-uri.zip': uri('buffers', 'data:application/octet-stream;base64,AAAA'),
        'web-uri.zip': uri('images', 'https://example.invalid/print.png'),
        'query.zip': uri('buffers', 'scene.bin?x=1'),
        'missing.zip': uri('buffers', 'other.bin'),
        'licence-texture.zip': uri('images', 'license.txt'),
        'bin-texture.zip': uri('images', 'scene.bin'),
        'bad-percent.zip': uri('buffers', 'scene%2.bin'),
        'old-version.zip': lambda d: d['asset'].update(version='1.0'),
        'view-outside.zip': lambda d: d['bufferViews'][0].update(byteOffset=d['buffers'][0]['byteLength']),
        'short-buffer.zip': lambda d: d['buffers'][0].update(byteLength=d['buffers'][0]['byteLength'] + 4),
        'no-uri-buffer.zip': lambda d: d['buffers'][0].pop('uri'),
    }
    for name, change in bad.items():
        variant(name, change)
    # One 3 MiB file named by 40 buffers: each opening counts, so this stops at the 96 MiB limit.
    d = json.loads(json.dumps(doc))
    d['buffers'] += [dict(uri='scene.bin', byteLength=4) for _ in range(40)]
    f = dict(files)
    f['scene.gltf'] = json.dumps(d).encode()
    f['scene.bin'] = files['scene.bin'] + bytes(3 << 20)
    (base / 'buffer-twice.zip').write_bytes(make_zip(f))

    f = dict(files)
    f['textures/Shirt Print.png'] = b'GIF89a' + bytes(64)
    (base / 'wrong-magic.zip').write_bytes(make_zip(f))
    f = dict(files)
    f['other.gltf'] = f['scene.gltf']
    (base / 'two-scenes.zip').write_bytes(make_zip(f))
    f = {k: v for k, v in files.items() if k != 'scene.gltf'}
    (base / 'no-scene.zip').write_bytes(make_zip(f))
    (base / 'unsafe-name.zip').write_bytes(make_zip(list(files.items()) + [('../evil.png', b'\x89PNG\r\n\x1a\n')]))
    (base / 'duplicate.zip').write_bytes(make_zip(list(files.items()) + [('scene.bin', files['scene.bin'])]))

    stored = make_zip(files, zipfile.ZIP_STORED)
    at = central(stored, 'scene.bin')
    (base / 'crc.zip').write_bytes(patch(stored, at + 16, '<I', struct.unpack_from('<I', stored, at + 16)[0] ^ 1))
    (base / 'encrypted.zip').write_bytes(patch(stored, at + 8, '<H', 1))
    (base / 'zip64.zip').write_bytes(patch(stored, at + 20, '<I', 0xffffffff))
    (base / 'method.zip').write_bytes(patch(stored, at + 10, '<H', 12))
    (base / 'declared-huge.zip').write_bytes(patch(stored, at + 24, '<I', 0x7fffffff))
    end = stored.rindex(b'PK\5\6')
    (base / 'split.zip').write_bytes(patch(stored, end + 4, '<H', 1))
    (base / 'truncated.zip').write_bytes(stored[:len(stored) // 2])
    (base / 'not-a-zip.zip').write_bytes(b'glTF' + bytes(60))
    # A stream that unpacks far beyond what its record states: stopped at the stated size.
    f = dict(files)
    f['scene.bin'] = bytes(8 << 20)
    lying = make_zip(f)
    at = central(lying, 'scene.bin')
    (base / 'bomb.zip').write_bytes(patch(lying, at + 24, '<I', len(files['scene.bin'])))
    # A real 100 MiB file of zeros (about 100 KB packed): refused from the declared size, before inflating.
    f = dict(files)
    f['scene.bin'] = bytes(100 << 20)
    (base / 'big.zip').write_bytes(make_zip(f))


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--export':
        fixtures(Path(sys.argv[2]))
    else:
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            fixtures(folder / 'fixtures')
            subprocess.run([os.environ.get('CXX', 'clang++'), '-std=c++20', '-O0', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                            '-Isource/src', 'tests/model_delivery.cpp', '-o', folder / 'check'], cwd=ROOT, check=True)
            subprocess.run([folder / 'check', folder / 'fixtures'], cwd=folder, check=True)
