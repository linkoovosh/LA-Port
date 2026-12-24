"""Self-made fixtures for tests/garment_studio.py. No game data, no downloads.

- garments: a multicolour, textured, rigged T-shirt GLB with a removable mannequin, the same shirt as an unrigged OBJ
  in centimetres with MTL and PNG, shorts with a baseline JPEG texture, and damaged files;
- synthetic stand-ins for the decoded game files (the garment carrier and both leads' bodies), laid out by the rules
  the repository's own Python codec reads (tools/clothing/app/gta6imp: drawable.py, writer.py, autokit.palettes);
- a mock vicerpf (ls --json, extract -p) over a fake game folder.
"""
import hashlib
import json
import math
import os
import stat
import struct
import sys
import zlib
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'clothing' / 'app'))
from gta6imp import drawable as D, writer as W  # noqa: E402
from gta6imp.name64 import name64  # noqa: E402

SYS, GFX = 0x50000000, 0x60000000


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = ((h + c) * 1025) & 0xffffffff
        h ^= h >> 6
    h = h * 9 & 0xffffffff
    return ((h ^ (h >> 11)) * 32769) & 0xffffffff


# ---------------------------------------------------------------- images
def png(w, h, rgba, palette=None):
    if palette is not None:  # 4-bit indexed
        rows = []
        for y in range(h):
            row = bytearray()
            for x in range(0, w, 2):
                a = rgba[y * w + x]
                b = rgba[y * w + x + 1] if x + 1 < w else 0
                row.append(a << 4 | b)
            rows.append(b'\0' + bytes(row))
        ihdr = struct.pack('>IIBBBBB', w, h, 4, 3, 0, 0, 0)
        extra = [(b'PLTE', bytes(c for rgb in palette for c in rgb))]
    else:
        rows = [b'\1' + bytes(np.diff(np.frombuffer(rgba[y * w * 4:(y + 1) * w * 4], 'u1').reshape(w, 4).astype(np.int16), axis=0,
                                    prepend=0).astype('u1').ravel()) for y in range(h)]  # filter 1 (Sub)
        ihdr = struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)
        extra = []

    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    out = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', ihdr)
    for t, d in extra:
        out += chunk(t, d)
    return out + chunk(b'IDAT', zlib.compress(b''.join(rows), 9)) + chunk(b'IEND', b'')


def jpeg(w, h, rgb):
    """Baseline JPEG (SOF0, 4:4:4, fixed-length Huffman codes, quantiser 2): a test encoder, not a good one."""
    zz = [0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
          35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63]
    q = 2
    ac_syms = [0x00, 0xF0] + [(r << 4) | s for r in range(16) for s in range(1, 11)]
    ac_code = {s: i for i, s in enumerate(ac_syms)}
    img = np.frombuffer(rgb, 'u1').reshape(h, w, 3).astype(np.float64)
    Y = 0.299 * img[..., 0] + 0.587 * img[..., 1] + 0.114 * img[..., 2]
    Cb = -0.168736 * img[..., 0] - 0.331264 * img[..., 1] + 0.5 * img[..., 2] + 128
    Cr = 0.5 * img[..., 0] - 0.418688 * img[..., 1] - 0.081312 * img[..., 2] + 128
    bits = []

    def put(v, n):
        for i in range(n - 1, -1, -1):
            bits.append((v >> i) & 1)

    def cat(v):
        v = abs(v)
        n = 0
        while v:
            n += 1
            v >>= 1
        return n
    C = np.array([[(math.sqrt(0.5) if u == 0 else 1) * math.cos((2 * x + 1) * u * math.pi / 16) / 2 for x in range(8)] for u in range(8)])
    pred = [0, 0, 0]
    for by in range(0, h, 8):
        for bx in range(0, w, 8):
            for k, ch in enumerate((Y, Cb, Cr)):
                blk = np.zeros((8, 8))
                part = ch[by:by + 8, bx:bx + 8]
                blk[:part.shape[0], :part.shape[1]] = part
                blk -= 128
                F = C @ blk @ C.T
                coef = [int(round(F.flat[zz[i]] / q)) for i in range(64)]
                d = coef[0] - pred[k]
                pred[k] = coef[0]
                s = cat(d)
                put(s, 4)
                if s:
                    put(d if d > 0 else d + (1 << s) - 1, s)
                run = 0
                for i in range(1, 64):
                    v = coef[i]
                    if v == 0:
                        run += 1
                        continue
                    while run > 15:
                        put(ac_code[0xF0], 8)
                        run -= 16
                    s = min(cat(v), 10)
                    v = max(min(v, 1023), -1023)
                    put(ac_code[(run << 4) | s], 8)
                    put(v if v > 0 else v + (1 << s) - 1, s)
                    run = 0
                if run:
                    put(ac_code[0x00], 8)
    while len(bits) % 8:
        bits.append(1)
    data = bytearray()
    for i in range(0, len(bits), 8):
        b = int(''.join(map(str, bits[i:i + 8])), 2)
        data.append(b)
        if b == 0xFF:
            data.append(0)

    def seg(m, d):
        return bytes([0xFF, m]) + struct.pack('>H', len(d) + 2) + d
    dqt = bytes([0]) + bytes([q] * 64)
    sof = struct.pack('>BHHB', 8, h, w, 3) + bytes([1, 0x11, 0, 2, 0x11, 0, 3, 0x11, 0])
    dc_counts = [0, 0, 0, 12] + [0] * 12
    ac_counts = [0] * 7 + [len(ac_syms)] + [0] * 8
    dht = bytes([0x00]) + bytes(dc_counts) + bytes(range(12)) + bytes([0x10]) + bytes(ac_counts) + bytes(ac_syms)
    sos = bytes([3, 1, 0x00, 2, 0x00, 3, 0x00, 0, 63, 0])
    return b'\xFF\xD8' + seg(0xDB, dqt) + seg(0xC0, sof) + seg(0xC4, dht) + seg(0xDA, sos) + bytes(data) + b'\xFF\xD9'


# ---------------------------------------------------------------- glTF
class Gltf:
    def __init__(self):
        self.bin = bytearray()
        self.doc = dict(asset=dict(version='2.0', generator='Modmee garment test'), buffers=[], bufferViews=[], accessors=[], meshes=[],
                        nodes=[], materials=[], scenes=[dict(nodes=[])], scene=0)

    def view(self, data):
        while len(self.bin) % 4:
            self.bin.append(0)
        self.doc['bufferViews'].append(dict(buffer=0, byteOffset=len(self.bin), byteLength=len(data)))
        self.bin += data
        return len(self.doc['bufferViews']) - 1

    def acc(self, arr, ctype, kind, minmax=False):
        arr = np.ascontiguousarray(arr)
        v = self.view(arr.tobytes())
        a = dict(bufferView=v, componentType=ctype, count=len(arr), type=kind)
        if minmax:
            a['min'] = arr.min(0).tolist()
            a['max'] = arr.max(0).tolist()
        self.doc['accessors'].append(a)
        return len(self.doc['accessors']) - 1

    def image(self, data, mime):
        v = self.view(data)
        self.doc.setdefault('images', []).append(dict(bufferView=v, mimeType=mime))
        self.doc.setdefault('textures', []).append(dict(source=len(self.doc['images']) - 1))
        return len(self.doc['textures']) - 1

    def material(self, name, rgba=(1, 1, 1, 1), texture=None):
        m = dict(name=name, pbrMetallicRoughness=dict(baseColorFactor=list(rgba)))
        if texture is not None:
            m['pbrMetallicRoughness']['baseColorTexture'] = dict(index=texture)
        self.doc['materials'].append(m)
        return len(self.doc['materials']) - 1

    def mesh(self, name, prims):
        out = []
        for p in prims:
            at = dict(POSITION=self.acc(np.asarray(p['pos'], '<f4'), 5126, 'VEC3', True), NORMAL=self.acc(np.asarray(p['nrm'], '<f4'), 5126, 'VEC3'))
            if 'uv' in p:
                at['TEXCOORD_0'] = self.acc(np.asarray(p['uv'], '<f4'), 5126, 'VEC2')
            if 'joints' in p:
                at['JOINTS_0'] = self.acc(np.asarray(p['joints'], '<u2'), 5123, 'VEC4')
                at['WEIGHTS_0'] = self.acc(np.asarray(p['weights'], '<f4'), 5126, 'VEC4')
            out.append(dict(attributes=at, indices=self.acc(np.asarray(p['idx'], '<u4'), 5125, 'SCALAR'), material=p['material']))
        self.doc['meshes'].append(dict(name=name, primitives=out))
        return len(self.doc['meshes']) - 1

    def node(self, **kw):
        self.doc['nodes'].append(kw)
        return len(self.doc['nodes']) - 1

    def glb(self):
        self.doc['buffers'] = [dict(byteLength=len(self.bin))]
        js = json.dumps(self.doc, separators=(',', ':')).encode()
        js += b' ' * (-len(js) % 4)
        bn = bytes(self.bin) + b'\0' * (-len(self.bin) % 4)
        total = 12 + 8 + len(js) + 8 + len(bn)
        return struct.pack('<4sII', b'glTF', 2, total) + struct.pack('<I4s', len(js), b'JSON') + js + struct.pack('<I4s', len(bn), b'BIN\0') + bn


def tube(rings, n=16, cap_start=False, cap_end=False):
    """rings: [(centre xyz, axis 'x'|'y', rx, rz)] -> pos, nrm, uv, idx (outward winding)"""
    pos, nrm, uv, idx = [], [], [], []
    for i, (c, axis, r1, r2) in enumerate(rings):
        for k in range(n + 1):
            a = 2 * math.pi * k / n
            if axis == 'y':
                d = np.array([math.cos(a) * r1, 0, math.sin(a) * r2])
            else:
                d = np.array([0, math.cos(a) * r1, math.sin(a) * r2])
            pos.append(np.array(c) + d)
            nrm.append(d / max(1e-9, np.linalg.norm(d)))
            uv.append((k / n, i / max(1, len(rings) - 1)))
    for i in range(len(rings) - 1):
        for k in range(n):
            a, b = i * (n + 1) + k, i * (n + 1) + k + 1
            c, d = a + n + 1, b + n + 1
            idx += [a, c, b, b, c, d]
    for cap, i in ((cap_start, 0), (cap_end, len(rings) - 1)):
        if not cap:
            continue
        centre = len(pos)
        pos.append(np.array(rings[i][0]))
        nrm.append(np.array([0, -1 if i == 0 else 1, 0]) if rings[i][1] == 'y' else np.array([-1 if i == 0 else 1, 0, 0]))
        uv.append((0.5, 0.5))
        for k in range(n):
            a, b = i * (n + 1) + k, i * (n + 1) + k + 1
            idx += [a, b, centre] if i == 0 else [b, a, centre]
    return np.array(pos, '<f4'), np.array(nrm, '<f4'), np.array(uv, '<f4'), np.array(idx, '<u4')


BONES = [('mixamorig:Hips', -1, (0, 1.00, 0)), ('mixamorig:Spine', 0, (0, 1.12, 0)), ('mixamorig:Spine2', 1, (0, 1.34, 0)),
         ('mixamorig:Neck', 2, (0, 1.50, 0)), ('mixamorig:Head', 3, (0, 1.60, 0)),
         ('mixamorig:LeftArm', 2, (0.18, 1.44, 0)), ('mixamorig:LeftForeArm', 5, (0.46, 1.44, 0)), ('mixamorig:LeftHand', 6, (0.72, 1.44, 0)),
         ('mixamorig:RightArm', 2, (-0.18, 1.44, 0)), ('mixamorig:RightForeArm', 8, (-0.46, 1.44, 0)), ('mixamorig:RightHand', 9, (-0.72, 1.44, 0)),
         ('mixamorig:LeftUpLeg', 0, (0.09, 0.95, 0)), ('mixamorig:LeftLeg', 11, (0.09, 0.52, 0)), ('mixamorig:LeftFoot', 12, (0.09, 0.08, 0)),
         ('mixamorig:RightUpLeg', 0, (-0.09, 0.95, 0)), ('mixamorig:RightLeg', 14, (-0.09, 0.52, 0)), ('mixamorig:RightFoot', 15, (-0.09, 0.08, 0))]


def skin_by_height(pos, pairs):
    """weights by height between bone heights: pairs [(bone, y)] sorted by y"""
    j = np.zeros((len(pos), 4), '<u2')
    w = np.zeros((len(pos), 4), '<f4')
    ys = [y for _, y in pairs]
    for i, p in enumerate(pos):
        y = p[1]
        if y <= ys[0]:
            j[i, 0], w[i, 0] = pairs[0][0], 1
            continue
        if y >= ys[-1]:
            j[i, 0], w[i, 0] = pairs[-1][0], 1
            continue
        k = max(t for t in range(len(ys)) if ys[t] <= y)
        t = (y - ys[k]) / (ys[k + 1] - ys[k])
        j[i, :2] = pairs[k][0], pairs[k + 1][0]
        w[i, :2] = 1 - t, t
    return j, w


def skin_by_x(pos, pairs):
    j = np.zeros((len(pos), 4), '<u2')
    w = np.zeros((len(pos), 4), '<f4')
    xs = [x for _, x in pairs]
    for i, p in enumerate(pos):
        x = abs(p[0])
        k = 0
        while k + 1 < len(xs) and xs[k + 1] <= x:
            k += 1
        if k + 1 >= len(xs):
            j[i, 0], w[i, 0] = pairs[-1][0], 1
            continue
        t = min(1, max(0, (x - xs[k]) / (xs[k + 1] - xs[k])))
        j[i, :2] = pairs[k][0], pairs[k + 1][0]
        w[i, :2] = 1 - t, t
    return j, w


def shirt_texture():
    w = h = 64
    px = bytearray()
    for y in range(h):
        for x in range(w):
            if 29 <= y < 35:
                px += bytes((235, 235, 235, 255))  # a white stripe
            elif y < 32:
                px += bytes((200, 30, 30, 255))    # red above
            else:
                px += bytes((20, 30, 120, 255))    # navy below
    return png(w, h, bytes(px))


def shirt_parts():
    torso = tube([((0, 1.00 + 0.5 * i / 10, 0), 'y', 0.19, 0.13) for i in range(11)])
    left = tube([((0.17 + 0.28 * i / 6, 1.44, 0), 'x', 0.07, 0.07) for i in range(7)])
    right = tube([((-0.17 - 0.28 * i / 6, 1.44, 0), 'x', 0.07, 0.07) for i in range(7)])
    return torso, left, right


def rigged_shirt_glb(with_mannequin=True,full=False):
    g = Gltf()
    # skeleton: joint nodes with local translations; inverse bind = minus the world position
    joints = []
    for name, parent, at in BONES:
        local = np.array(at) - (np.array(BONES[parent][2]) if parent >= 0 else 0)
        joints.append(g.node(name=name, translation=[float(v) for v in local]))
    for i, (name, parent, at) in enumerate(BONES):
        if parent >= 0:
            g.doc['nodes'][joints[parent]].setdefault('children', []).append(joints[i])
    ibm = np.stack([np.array([[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [-at[0], -at[1], -at[2], 1]], '<f4') for _, _, at in BONES])
    v = g.view(ibm.tobytes())
    g.doc['accessors'].append(dict(bufferView=v, componentType=5126, count=len(BONES), type='MAT4'))
    g.doc['skins'] = [dict(joints=joints, inverseBindMatrices=len(g.doc['accessors']) - 1, skeleton=joints[0])]
    tex = g.image(shirt_texture(), 'image/png')
    m_print = g.material('ShirtPrint', texture=tex)
    m_sleeve = g.material('Sleeves', rgba=(0.05, 0.45, 0.10, 1))
    torso, left, right = shirt_parts()
    tj, tw = skin_by_height(torso[0], [(0, 1.0), (1, 1.12), (2, 1.34), (3, 1.50)])
    lj, lw = skin_by_x(left[0], [(2, 0.0), (5, 0.18), (6, 0.46)])
    rj, rw = skin_by_x(right[0], [(2, 0.0), (8, 0.18), (9, 0.46)])
    shirt = g.mesh('Shirt', [dict(pos=torso[0], nrm=torso[1], uv=torso[2], idx=torso[3], joints=tj, weights=tw, material=m_print),
                             dict(pos=left[0], nrm=left[1], uv=left[2], idx=left[3], joints=lj, weights=lw, material=m_sleeve),
                             dict(pos=right[0], nrm=right[1], uv=right[2], idx=right[3], joints=rj, weights=rw, material=m_sleeve)])
    nodes = [joints[0], g.node(name='Shirt', mesh=shirt, skin=0)]
    if with_mannequin:
        m_skin = g.material('Skin', rgba=(0.8, 0.62, 0.5, 1))
        body = tube([((0, 0.92 + 0.62 * i / 12, 0), 'y', 0.16, 0.11) for i in range(13)], cap_start=True, cap_end=True)
        head = tube([((0, 1.55 + 0.25 * i / 6, 0), 'y', 0.09 * math.sin(math.pi * (i + 0.5) / 7), 0.1 * math.sin(math.pi * (i + 0.5) / 7)) for i in range(7)], cap_start=True,
                    cap_end=True)
        bj, bw = skin_by_height(body[0], [(0, 0.95), (1, 1.12), (2, 1.34), (3, 1.50)])
        hj = np.zeros((len(head[0]), 4), '<u2')
        hj[:, 0] = 4
        hw = np.zeros((len(head[0]), 4), '<f4')
        hw[:, 0] = 1
        mesh = g.mesh('Body', [dict(pos=body[0], nrm=body[1], uv=body[2], idx=body[3], joints=bj, weights=bw, material=m_skin),
                               dict(pos=head[0], nrm=head[1], uv=head[2], idx=head[3], joints=hj, weights=hw, material=m_skin)])
        nodes.append(g.node(name='Body', mesh=mesh, skin=0))
        if full:
            limbs=[]
            for side,sign in enumerate((1,-1)):
                a,l=5+3*side,11+3*side
                arm=tube([((sign*x,1.44,0),'x',.043,.046) for x in np.linspace(.18,.82,11)[::sign]],cap_start=True,cap_end=True)
                leg=tube([((sign*.09,y,0),'y',.068,.08) for y in np.linspace(.01,.99,13)],cap_start=True,cap_end=True)
                for shape,(j,w) in ((arm,skin_by_x(arm[0],[(a,.18),(a+1,.46),(a+2,.72)])),
                                    (leg,skin_by_height(leg[0],[(l+2,.08),(l+1,.52),(l,.95)]))):
                    p,n,uv,t=shape
                    limbs.append(dict(pos=p,nrm=n,uv=uv,idx=t,joints=j,weights=w,material=m_skin))
            nodes.append(g.node(name='Limbs',mesh=g.mesh('Limbs',limbs),skin=0))
    g.doc['scenes'][0]['nodes'] = nodes
    return g.glb()


def obj_shirt(folder):
    """the shirt without bones, in centimetres, as OBJ + MTL + PNG"""
    torso, left, right = shirt_parts()
    lines = ['mtllib shirt.mtl']
    vs, vts, n = [], [], 0
    groups = []
    for name, mat, part in (('torso', 'print', torso), ('sleeve_l', 'green', left), ('sleeve_r', 'green', right)):
        lines.append('o ' + name)
        lines.append('usemtl ' + mat)
        for p in part[0]:
            lines.append('v %.4f %.4f %.4f' % tuple(p * 100))
        for t in part[2]:
            lines.append('vt %.5f %.5f' % (t[0], 1 - t[1]))
        tri = part[3].reshape(-1, 3)
        for a, b, c in tri:
            lines.append('f %d/%d %d/%d %d/%d' % (a + 1 + n, a + 1 + n, b + 1 + n, b + 1 + n, c + 1 + n, c + 1 + n))
        n += len(part[0])
    (folder / 'shirt.obj').write_text('\n'.join(lines) + '\n')
    (folder / 'shirt.mtl').write_text('newmtl print\nKd 1 1 1\nmap_Kd shirt.png\nnewmtl green\nKd 0.05 0.45 0.10\n')
    (folder / 'shirt.png').write_bytes(shirt_texture())


def shorts_jpeg_glb():
    g = Gltf()
    w = h = 32
    rgb = bytearray()
    for y in range(h):
        for x in range(w):
            rgb += bytes((240, 200, 40)) if x < 16 else bytes((40, 160, 220))  # yellow / sky blue halves
    tex = g.image(jpeg(w, h, bytes(rgb)), 'image/jpeg')
    m = g.material('Denim', texture=tex)
    legs = []
    for side in (1, -1):
        legs.append(tube([((side * 0.1, 0.55 + 0.4 * i / 6, 0), 'y', 0.09, 0.09) for i in range(7)]))
    waist = tube([((0, 0.95 + 0.08 * i / 3, 0), 'y', 0.18, 0.12) for i in range(4)])
    prims = [dict(pos=p[0], nrm=p[1], uv=p[2], idx=p[3], material=m) for p in legs + [waist]]
    g.doc['scenes'][0]['nodes'] = [g.node(name='Shorts', mesh=g.mesh('Shorts', prims))]
    return g.glb()


def damaged(folder):
    good = rigged_shirt_glb(False)
    out = {}
    out['truncated.glb'] = good[:len(good) // 3]
    bad_json = bytearray(good)
    j = bad_json.find(b'"meshes"')
    bad_json[j:j + 8] = b'"meshes{'
    out['badjson.glb'] = bytes(bad_json)
    out['notglb.glb'] = b'this is not a model'
    out['faces.obj'] = b'v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n'
    g = Gltf()
    g.doc['buffers'] = [dict(byteLength=12, uri='../outside.bin')]
    out['escape.gltf'] = json.dumps(dict(asset=dict(version='2.0'), buffers=[dict(byteLength=12, uri='../outside.bin')])).encode()
    out['web.gltf'] = json.dumps(dict(asset=dict(version='2.0'), buffers=[dict(byteLength=12, uri='https://example.invalid/a.bin')])).encode()
    # a texture with a bad checksum: the garment is still read, the texture is reported and its material colour used
    g = Gltf()
    tex = bytearray(shirt_texture())
    tex[40] ^= 0xFF
    t = g.image(bytes(tex), 'image/png')
    torso, _, _ = shirt_parts()
    m = g.material('Print', rgba=(0.2, 0.2, 0.9, 1), texture=t)
    g.doc['scenes'][0]['nodes'] = [g.node(name='Top', mesh=g.mesh('Top', [dict(pos=torso[0], nrm=torso[1], uv=torso[2], idx=torso[3], material=m)]))]
    out['badtexture.glb'] = g.glb()
    for name, data in out.items():
        (folder / name).write_bytes(data)
    return sorted(out)


# ---------------------------------------------------------------- synthetic decoded drawables
def octa(n):
    return D.octa_encode(np.asarray(n, np.float64))


def drawable(levels, base_name, palette, streams8=False, short=False):
    """levels: [(pos (n,3) clothing space, tris (m,3), uv (n,2), joints (n,4 table positions), weights (n,4 u8), extra slots)]
    -> decoded bytes (system + graphics), virtual size. One model, one geometry per level, sorted joint table per geometry.
    short: the records of the joint tables do not say their size a second time, as the game's do."""
    sys_ = bytearray(0x40)
    gfx = bytearray()

    def alloc(n, align=16):
        while len(sys_) % align:
            sys_.append(0)
        at = len(sys_)
        sys_.extend(b'\0' * n)
        return at

    def galloc(data):
        while len(gfx) % 16:
            gfx.append(0)
        at = len(gfx)
        gfx.extend(data)
        while len(gfx) % 16:
            gfx.append(0)
        return at
    struct.pack_into('<I', sys_, 0x28, joaat(base_name))  # the embedded base name hash
    geoms = []
    boxes = []
    for li, (pos, tris, uv, jn, wt, extra) in enumerate(levels):
        pos = np.asarray(pos, np.float64)
        nv = len(pos)
        slots = D.model_to_slots(pos, 1)
        base, step = D.fit_quantiser(slots)
        q = D.encode_positions(slots, base, step)
        nrm = pos - pos.mean(0)
        nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-9)
        streams = {1: (0x25, np.tile(np.array([10, 6, 20, 255], 'u1'), (nv, 1)).tobytes()),
                   2: (0x21, octa(nrm).tobytes()),
                   3: (0x28, np.rint(np.asarray(uv) * 8192).astype('<i2').tobytes()),
                   6: (0x25, np.asarray(wt, 'u1').tobytes()),
                   8: (0x25, np.asarray(jn, 'u1').tobytes()),
                   11: (0x27, D.tangent_encode(np.tile([1.0, 0, 0], (nv, 1)), np.ones(nv)).tobytes()),
                   17: (0x25, (np.arange(nv * 4) % 251).astype('u1').tobytes())}
        if streams8 and li == 0:
            streams[7] = (0x25, np.zeros((nv, 4), 'u1').tobytes())
            streams[9] = (0x25, np.asarray(jn, 'u1').tobytes())
        streams.update(extra)
        blob = bytearray(0x80)
        struct.pack_into('<I', blob, 0, 0x4042)
        data = bytearray(q.tobytes())
        offs = {0: 0x80}
        for s in sorted(streams):
            offs[s] = 0x80 + len(data)
            data += streams[s][1]
        for s, o in offs.items():
            fmt = 0x42 if s == 0 else streams[s][0]
            struct.pack_into('<I', blob, s * 4, ((o // 2) << 8) | fmt)
        struct.pack_into('<3f', blob, 0x60, *base)
        struct.pack_into('<I', blob, 0x6C, 1)
        struct.pack_into('<3f', blob, 0x70, *step)
        vb = bytes(blob + data)
        ml, words, remap = D.build_meshlets(np.asarray(tris), max_verts=128, max_tris=128)
        ib = bytearray(struct.pack('<HHII', len(ml), 0, len(words), len(remap)))
        for (ts, nt, rs, vl) in ml:
            P = pos[np.array(vl)]
            r = float(np.linalg.norm(P - (P.min(0) + P.max(0)) / 2, axis=1).max())
            hi = int(np.frombuffer(np.array([max(r * 1.6, 1e-3)], '<f2').tobytes(), '<u2')[0])
            a = (hi << 16) | ((len(vl) - 1) & 0x7F) | (((nt - 1) & 0x7F) << 7)
            x, y, z = (int(math.floor(v * 8)) + 2048 for v in P.min(0) + P.max(0))
            ib += struct.pack('<IHHII', a, rs & 0xFFFF, ts & 0xFFFF, x | y << 12, z | 0x4000 | 0x1234 << 16)  # (all face one way)
        ib += words.tobytes() + remap.tobytes()
        ib += b'\0' * (-len(ib) % 16)
        vb_off, ib_off = galloc(vb), galloc(bytes(ib))
        vbs = alloc(0x50)
        struct.pack_into('<IHHI', sys_, vbs + 8, len(vb) // 4, 4, 8, 0)
        struct.pack_into('<Q', sys_, vbs + 0x18, GFX + vb_off)
        ibs = alloc(0x20)
        struct.pack_into('<IHHI', sys_, ibs + 8, len(ib) // 4, 4, 9, 0)
        struct.pack_into('<Q', sys_, ibs + 0x18, GFX + ib_off)
        decl = alloc(0x140)
        for s, o in offs.items():
            struct.pack_into('<I', sys_, decl + 4 * W.DECL_SLOT[s], o)
        struct.pack_into('<I', sys_, decl + W.DECL_TAIL, (nv << 10) | 0x3F)
        struct.pack_into('<Q', sys_, vbs + 0x40, SYS + decl)
        holder = alloc(0x20)
        struct.pack_into('<Q', sys_, holder, SYS + ibs)
        struct.pack_into('<HHI', sys_, holder + 8, len(ml), len(words), len(remap) << 8)
        rec = alloc(0x40)
        struct.pack_into('<Q', sys_, rec, SYS + vbs)
        struct.pack_into('<Q', sys_, rec + 0x38, SYS + holder)
        struct.pack_into('<H', sys_, rec + 36, len(palette))
        geoms.append(rec)
        boxes.append((pos.min(0), pos.max(0)))
    # joint tables, in geometry order
    for rec in geoms:
        table = alloc(4 * len(palette))
        struct.pack_into('<%dI' % len(palette), sys_, table, *palette)
        hdr = alloc(32 if short else 40, 8)
        struct.pack_into('<IHHQQQ', sys_, hdr, 0x10001, len(palette), 1, SYS + rec, SYS + rec, SYS + table)
        if not short:
            struct.pack_into('<II', sys_, hdr + 32, len(palette), 0x103ff)
    # bounds: one box per geometry and the drawable's record
    for lo, hi in boxes:
        b = alloc(32)
        struct.pack_into('<8f', sys_, b, lo[0], lo[1], lo[2], lo[0], hi[0], hi[1], hi[2], hi[0])
    lo = np.min([b[0] for b in boxes], 0)
    hi = np.max([b[1] for b in boxes], 0)
    r = alloc(48)
    c = (lo + hi) / 2
    struct.pack_into('<12f', sys_, r, c[0], c[1], c[2], float(np.linalg.norm(hi - lo) / 2), lo[0], lo[1], lo[2], 0, hi[0], hi[1], hi[2], 0)
    # the drawable itself: one level per mesh, and its extension with one tilted box per mesh
    root, listed = alloc(0x100), alloc(16)
    struct.pack_into('<Q', sys_, 0x30, SYS + listed)
    struct.pack_into('<Q', sys_, listed, SYS + root)
    ext, tilted = alloc(0x60), alloc(0x50 * len(geoms))
    struct.pack_into('<Q', sys_, root + 0xB0, SYS + ext)
    struct.pack_into('<QH', sys_, ext + 0x40, SYS + tilted, len(geoms))
    for k, (rec, (lo, hi)) in enumerate(zip(geoms, boxes)):
        level, models, model, table = alloc(16), alloc(16), alloc(0x40), alloc(16)
        struct.pack_into('<Q', sys_, root + 0x50 + 8 * k, SYS + level)
        struct.pack_into('<QHH', sys_, level, SYS + models, 1, 1)
        struct.pack_into('<Q', sys_, models, SYS + model)
        struct.pack_into('<QHH', sys_, model + 8, SYS + table, 1, 1)
        struct.pack_into('<Q', sys_, table, SYS + rec - 8)
        struct.pack_into('<20f', sys_, tilted + 0x50 * k, *lo, 0, *hi, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0)
    pm = alloc(16 + 8 * 4)
    sys_[pm + 8] = 1
    sys_[pm + 9] = 2
    struct.pack_into('<Q', sys_, 8, SYS + pm)
    while len(sys_) % 16:
        sys_.append(0)
    while len(gfx) % 16:
        gfx.append(0)
    return bytes(sys_) + bytes(gfx), len(sys_)


def far_boxes(raw):
    """Read the tilted boxes of a written piece with nothing but offsets: [(low, high, axes)], and its points per mesh."""
    if raw[:4] == b'RSC8':
        v = struct.unpack_from('<I', raw, 8)[0] & 0x7ffffff0
        raw = raw[16:]
    else:
        raise AssertionError('not a loose piece')

    def at(o):
        return struct.unpack_from('<Q', raw, o)[0] - SYS
    root = at(at(0x30))
    ext = at(root + 0xB0)
    n = struct.unpack_from('<H', raw, ext + 0x48)[0] if ext > 0 else 0
    boxes = np.frombuffer(raw, '<f4', 20 * n, at(ext + 0x40) if n else 0).reshape(n, 5, 4)
    d = W.Drawable(raw, v)
    return boxes, [d.geometry(i)['pos'] for i in range(len(d.geos))]


def no_far_boxes(piece):
    """The same donor piece without tilted boxes: its drawable points at no extension."""
    piece = bytearray(piece)

    def at(o):
        return struct.unpack_from('<Q', piece, o)[0] - SYS
    struct.pack_into('<Q', piece, at(at(0x30)) + 0xB0, 0)
    return bytes(piece)


def check_far_boxes(raw):
    """From about 15 m on the game draws a mesh squeezed into its box: every one has to fit its mesh exactly."""
    boxes, points = far_boxes(raw)
    assert len(boxes) == len(points) > 0
    for box, p in zip(boxes, points):
        q = p @ box[2:, :3].T
        assert np.abs(q.min(0) - box[0, :3]).max() < 1e-4 and np.abs(q.max(0) - box[1, :3]).max() < 1e-4, (box, q.min(0), q.max(0))
        assert np.allclose(box[2:, :3] @ box[2:, :3].T, np.eye(3), atol=1e-5) and not box[:, 3].any()


def check_groups(raw):
    """The game leaves out a group of triangles whose sphere is out of sight or that faces away: the spheres have to hold
    their triangles, and what is new has no facing (the carrier's own groups all have one here)."""
    d = W.Drawable(raw[16:], struct.unpack_from('<I', raw, 8)[0] & 0x7ffffff0)
    for i in range(len(d.geos)):
        g = d.geometry(i)
        m, tris = g['meshlets'], np.asarray(g['tris'])
        owner = m['tris'].astype(np.int64) >> 21
        assert m['n'] == len(m['desc']) == owner.max() + 1
        for k, (a, _, _, c, z) in enumerate(m['desc']):
            assert z >> 12 == 0 and c >> 24 == 0, 'a group says which way it faces'
            at = (np.array([c & 0xFFF, c >> 12, z]) - 2047.5) / 16
            far = np.linalg.norm(g['pos'][np.unique(tris[owner == k])] - at, axis=1).max()
            assert far <= float(np.frombuffer(np.uint32(a).tobytes(), '<f2')[1]), 'a group lies outside its sphere'


def vest_mesh():
    """a closed box vest (clothing space: z up, front -y), its back panel the largest flat fabric"""
    zs = np.linspace(-0.08, 0.42, 9)
    ring = []
    for a in np.linspace(0, 2 * np.pi, 24, endpoint=False):
        ring.append((0.18 * math.cos(a), 0.12 * math.sin(a)))
    pos, uv, tris = [], [], []
    for i, z in enumerate(zs):
        for k, (x, y) in enumerate(ring):
            pos.append((x, y, z))
            uv.append((k / 24, i / 8))
    n = len(ring)
    for i in range(len(zs) - 1):
        for k in range(n):
            a, b = i * n + k, i * n + (k + 1) % n
            tris += [(a, b, a + n), (b, b + n, a + n)]
    return np.array(pos), np.array(tris), np.array(uv)


CARRIER = 'giletlifevest_mr1_000_regular_c_full_ws20'
NATIVE = ['SKEL_Pelvis', 'BM_Spine0', 'BM_Spine5', 'BM_Neck1', 'BM_Head', 'BM_L_UpperArm', 'BM_L_Forearm', 'SKEL_L_Hand', 'BM_L_Thigh', 'BM_L_Calf',
          'BM_L_Foot', 'BM_R_UpperArm', 'BM_R_Forearm', 'SKEL_R_Hand', 'BM_R_Thigh', 'BM_R_Calf', 'BM_R_Foot']


def palette72():
    """72 sorted joint ids: the body's own names first, then made-up fillers (as the carrier's table is full)"""
    nat = {joaat(n) for n in NATIVE}
    fill = sorted({joaat('modmee_test_joint_%02d' % i) for i in range(120)} - nat)
    return sorted(nat | set(fill[:72 - len(nat)]))


def carrier_files(short=False):
    pal = palette72()
    pos, tris, uv = vest_mesh()
    nv = len(pos)
    jn = np.zeros((nv, 4), 'u1')
    wt = np.zeros((nv, 4), 'u1')
    wt[:, 0] = 255
    lvl = (pos, tris, uv, jn, wt, {})
    out = {}
    for suffix, levels in (('+hi', [lvl]), ('', [lvl, lvl]), ('+lo', [lvl])):
        data, virt = drawable(levels, CARRIER, pal, streams8=suffix == '+hi', short=short)
        out[CARRIER + suffix] = (data, virt)
    return out


ARM_MUSCLES = ('BM_%s_Bicep BM_%s_Tricep BM_%s_DeltoidDefinition MH_%s_Bicep MH_%s_BicepBulge MH_%s_TricepLower MH_%s_ElbowCrease MH_%s_ElbowUpper '
               'RB_%s_Shoulder01 RB_%s_Shoulder02').split()


def muscle_names(around):
    """small joints under the skin: `around` of them in each of 9 rings of the trunk, 10 round each arm -> {joint id: where it pushes}"""
    out = {}
    for i in range(9):
        for a in range(around):
            t = 2 * math.pi * a / around
            out[joaat('modmee_test_muscle_%d_%d' % (i, a))] = (i, a, t)
    for side in 'LR':
        for a, name in enumerate(ARM_MUSCLES):
            out[joaat(name % side)] = (side, a, 2 * math.pi * a / len(ARM_MUSCLES))
    return out


def body_files(sex,full=False,muscles=0):
    """the lead's body as three skinned pieces: upper body with arms (regions in stream 13), legs, head.
    muscles: more than half of the skin of trunk and arms follows small joints besides, up to 6 joints a point (muscle_names)"""
    tag = 'fr1' if sex == 2 else 'mr1'
    k = 0.93 if sex == 2 else 1.0
    pal_ids = palette72() if full else sorted({joaat(n) for n in NATIVE} | set(muscle_names(muscles) if muscles else ()))
    at = {j: i for i, j in enumerate(pal_ids)}
    pieces = {}

    def tubes(spec):
        P, T, R, J, Wt = [], [], [], [], []
        for centres, radius, region, bones in spec:
            base = len(P)
            n = 16
            for i, c in enumerate(centres):
                d = np.array(centres[min(i + 1, len(centres) - 1)]) - np.array(centres[max(i - 1, 0)])
                d /= np.linalg.norm(d)
                side = np.cross(d, [0, 1, 0]) if abs(d[1]) < 0.9 else np.cross(d, [1, 0, 0])
                side /= np.linalg.norm(side)
                other = np.cross(side, d)
                for q in range(n):
                    a = 2 * math.pi * q / n
                    P.append(np.array(c) + (side * math.cos(a) + other * math.sin(a)) * radius[i])
                    R.append(region)
                    t = i / max(1, len(centres) - 1)
                    b0, b1 = bones
                    w1 = int(round(255 * t))
                    follows = {joaat(b0): 255 - w1, joaat(b1): w1}
                    if muscles and (region == 0x01 or region == 0x3b and i < 2):
                        follows = {j: w * .4 for j, w in follows.items()}
                        count = muscles if region == 0x01 else len(ARM_MUSCLES)
                        low, part = divmod(q * count / n, 1)
                        for turn, w in ((int(low), 1 - part), ((int(low) + 1) % count, part)):
                            if region == 0x01:
                                for ring, v in ((i, 2 / 3), (i + 1 if i < 8 else i - 1, 1 / 3)):
                                    follows[joaat('modmee_test_muscle_%d_%d' % (ring, turn))] = 153 * w * v
                            else:
                                follows[joaat(ARM_MUSCLES[turn] % ('L' if c[0] > 0 else 'R'))] = 153 * w
                        follows = {j: int(round(w)) for j, w in follows.items()}
                        follows[max(follows, key=follows.get)] += 255 - sum(follows.values())
                    row = [(w, at[j]) for j, w in follows.items()]
                    if muscles:
                        row = sorted((r for r in row if r[0]), reverse=True)
                    row += [(0, 0)] * ((8 if muscles else 4) - len(row))
                    J.append([j for _, j in row])
                    Wt.append([w for w, _ in row])
            for i in range(len(centres) - 1):
                for q in range(n):
                    a, b = base + i * n + q, base + i * n + (q + 1) % n
                    T += [(a, a + n, b), (b, a + n, b + n)]
        return np.array(P) * k, np.array(T), np.array(R), np.array(J, 'u1'), np.array(Wt, 'u1')

    def piece(name, spec):
        P, T, R, J, Wt = tubes(spec)
        uv = np.zeros((len(P), 2))
        regions = np.zeros((len(P), 4), 'u1')
        regions[:, 1] = R
        streams = {13: (0x25, regions.tobytes())}
        if muscles:
            streams.update({7: (0x25, Wt[:, 4:].tobytes()), 9: (0x25, J[:, 4:].tobytes())})
        data, virt = drawable([(P, T, uv, J[:, :4], Wt[:, :4], streams)], name, pal_ids)
        pieces[name] = (data, virt)
    torso = [(0, 0, z) for z in np.linspace(-0.12, 0.5, 9)]
    piece('hand_%s_000_nude_cull+hi' % tag, [
        (torso, [0.16] * 9, 0x01, ('SKEL_Pelvis', 'BM_Spine5')),
        ([(0.2, 0, 0.42), (0.42, 0, 0.24), (0.62, 0, 0.06)], [0.05, 0.04, 0.03], 0x3b, ('BM_L_UpperArm', 'BM_L_Forearm')),
        ([(-0.2, 0, 0.42), (-0.42, 0, 0.24), (-0.62, 0, 0.06)], [0.05, 0.04, 0.03], 0x3b, ('BM_R_UpperArm', 'BM_R_Forearm'))])
    piece('feet_%s_000_nude_cull+hi' % tag, [
        ([(0.1, 0, -0.08), (0.1, 0, -0.55), (0.1, 0, -1.0)], [0.085, 0.055, 0.04], 0, ('BM_L_Thigh', 'BM_L_Calf')),
        ([(-0.1, 0, -0.08), (-0.1, 0, -0.55), (-0.1, 0, -1.0)], [0.085, 0.055, 0.04], 0, ('BM_R_Thigh', 'BM_R_Calf'))])
    head = 'player_story000_00_head_fr1_lat_000_m+hi' if sex == 2 else 'player_story000_01_head_mr1_cau_000_m+hi'
    piece(head, [([(0, 0, 0.5), (0, 0, 0.55), (0, 0, 0.6), (0, 0, 0.65), (0, 0, 0.7), (0, 0, 0.74), (0, 0, 0.77)],
                   [0.055, 0.07, 0.09, 0.095, 0.09, 0.07, 0.04], 0, ('BM_Neck1', 'BM_Head'))])
    return pieces


ARCHIVE = {'giletlifevest': 'packs.rpf/packs/base/models/metapeds_g.rpf', 'hand_': 'packs.rpf/packs/base/models/metapeds_hand.rpf',
           'feet_': 'packs.rpf/packs/base/models/metapeds_f.rpf', 'player_story': 'packs.rpf/packs/base/models/metapeds_player.rpf'}


def fake_game(folder, files):
    """a game folder for the mock vicerpf: packs.rpf (a placeholder) and, per archive, the decoded files"""
    folder.mkdir(parents=True)
    (folder / 'packs.rpf').write_bytes(b'RPF9 placeholder for tests')
    index = {}
    store = folder / 'mock-store'
    store.mkdir()
    for name, (data, virt) in files.items():
        arch = next(a for k, a in ARCHIVE.items() if name.startswith(k))
        (store / (name + '.zdd')).write_bytes(data)
        index.setdefault(arch, {})[name] = virt
    (folder / 'mock-index.json').write_text(json.dumps(index))


MOCK_VICERPF = r'''#!/usr/bin/env python3
# A mock of vicerpf for tests, over a fake game folder, in vicerpf's own CLI shape (0x000NULL/vicerpf 0.2.1-0.7.0):
# global options (--json, --exe EXE) before the command; --version; ls ARCHIVE; extract ARCHIVE/ENTRY -o DIR.
# MOCK_VICERPF_VERSION (default 0.3.0); MOCK_VICERPF_NONAMES=1: no name list (rows and files by their hash);
# MOCK_VICERPF_FAIL=ls|all|lock: vicerpf's own error on stderr, exit 1; MOCK_VICERPF_LOG=FILE: each call's arguments.
import json, os, shutil, sys
from pathlib import Path
M = (1 << 64) - 1
def rotl(x, r): return ((x << r) | (x >> (64 - r))) & M
def fmix(k):
    k ^= k >> 33; k = (k * 0xff51afd7ed558ccd) & M; k ^= k >> 33; k = (k * 0xc4ceb9fe1a85ec53) & M
    return k ^ (k >> 33)
def name64(s):
    d = s.lower().encode(); c1, c2 = 0x87c37b91114253d5, 0x4cf5ad432745937f; h1 = h2 = 0; n = len(d) // 16
    for i in range(n):
        k1 = int.from_bytes(d[i * 16:i * 16 + 8], 'little'); k2 = int.from_bytes(d[i * 16 + 8:i * 16 + 16], 'little')
        h1 ^= (rotl((k1 * c1) & M, 31) * c2) & M; h1 = (rotl(h1, 27) + h2) & M; h1 = (h1 * 5 + 0x52dce729) & M
        h2 ^= (rotl((k2 * c2) & M, 33) * c1) & M; h2 = (rotl(h2, 31) + h1) & M; h2 = (h2 * 5 + 0x38495ab5) & M
    t = d[n * 16:]
    if len(t) > 8: h2 ^= (rotl((int.from_bytes(t[8:], 'little') * c2) & M, 33) * c1) & M
    if t: h1 ^= (rotl((int.from_bytes(t[:8], 'little') * c1) & M, 31) * c2) & M
    h1 ^= len(d); h2 ^= len(d); h1 = (h1 + h2) & M; h2 = (h2 + h1) & M; h1 = fmix(h1); h2 = fmix(h2)
    return (h1 + h2) & M
assert name64('data/version.txt') == 0xb25191f9e85dfda4
a = sys.argv[1:]
if os.environ.get('MOCK_VICERPF_LOG'):
    with open(os.environ['MOCK_VICERPF_LOG'], 'a') as f:
        f.write(json.dumps(a) + '\n')
if a == ['--version']:
    print('vicerpf ' + os.environ.get('MOCK_VICERPF_VERSION', '0.3.0'))
    sys.exit(0)
rest, i = [], 0
while i < len(a):
    if a[i] == '--exe': i += 1
    elif a[i] != '--json': rest.append(a[i])
    i += 1
fail, nonames = os.environ.get('MOCK_VICERPF_FAIL', ''), bool(os.environ.get('MOCK_VICERPF_NONAMES'))
def error(text):
    sys.stderr.write('error: ' + text + '\n')
    sys.exit(1)
def game_of(arch):
    p = Path(arch)
    while p.parent != p and not (p / 'mock-index.json').exists():
        p = p.parent
    return p
if fail == 'lock':
    error('opening packs.rpf: The process cannot access the file because it is being used by another process. (os error 32)')
if rest[:1] == ['ls'] and len(rest) == 2:
    if fail in ('ls', 'all'):
        error('mock: this archive cannot be listed')
    g = game_of(rest[1]); index = json.loads((g / 'mock-index.json').read_text())
    rel = rest[1].replace('\\', '/')[len(str(g).replace('\\', '/')) + 1:]
    for name, virt in sorted(index.get(rel, {}).items()):
        print(json.dumps({'path': rel + '/' + name, 'name': None if nonames else name, 'hash': '%016x' % name64(name), 'type': 'zdd', 'virtual': virt}))
    sys.exit(0)
if rest[:1] == ['extract'] and len(rest) == 4 and rest[2] == '-o':
    if fail == 'all':
        error('mock: nothing can be extracted')
    arch, file = rest[1].replace('\\', '/').rsplit('/', 1)
    g = game_of(arch); out = Path(rest[3]); out.mkdir(parents=True, exist_ok=True)
    stem = file[:-4] if file.lower().endswith('.zdd') else file
    shutil.copyfile(g / 'mock-store' / file, out / (('%016x.zdd' % name64(stem)) if nonames else file))
    print('1 extracted, 0 failed')
    sys.exit(0)
error('mock: unexpected arguments ' + ' '.join(a))
'''


def mock_vicerpf(path):
    path.write_text(MOCK_VICERPF)
    path.chmod(path.stat().st_mode | stat.S_IXUSR)


def sha(b):
    return hashlib.sha256(b).hexdigest()
