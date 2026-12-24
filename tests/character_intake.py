"""Models as players really have them: loose file layout, other bone names, missing joints, loose parts, see-through
pictures, heavy meshes. Everything is made up here; the reference is the same body with plain Mixamo names."""
from pathlib import Path
import contextlib
import hashlib
import io
import json
import struct
import sys
import tempfile
from types import SimpleNamespace

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'tools'/'characters'), str(ROOT/'tests')]
from gta6imp import wctexture as T  # noqa: E402
from tools import bones, custom_rig as C, intake, local_gltf, simplify, wholechar as W  # noqa: E402
import _finished_fixture as F  # noqa: E402

SIDES = 'UpperArm Forearm Hand', 'Thigh Calf Foot'


def style(middle, limbs, left='L', right='R'):
    arm, leg = limbs[:3], limbs[3:]
    return middle.split('|') + [n.replace('%', s) for part in (arm, leg) for s in (left, right) for n in part]


STYLES = {
    'mixamo': style('mixamorig:Hips|mixamorig:Spine|mixamorig:Spine2|mixamorig:Neck|mixamorig:Head',
                    ['mixamorig:%'+n for n in ('Arm', 'ForeArm', 'Hand', 'UpLeg', 'Leg', 'Foot')], 'Left', 'Right'),
    'rigify': style('DEF-spine|DEF-spine.001|DEF-spine.003|DEF-spine.004|DEF-spine.006',
                    ['DEF-%s.%%' % n for n in ('upper_arm', 'forearm', 'hand', 'thigh', 'shin', 'foot')]),
    'daz': style('hip|abdomenLower|chestLower|neckLower|head',
                 ['%'+n for n in ('ShldrBend', 'ForearmBend', 'Hand', 'ThighBend', 'Shin', 'Foot')], 'l', 'r'),
    'biped': style('Bip01 Pelvis|Bip01 Spine|Bip01 Spine2|Bip01 Neck|Bip01 Head',
                   ['Bip01 % '+n for n in ('UpperArm', 'Forearm', 'Hand', 'Thigh', 'Calf', 'Foot')]),
    'mmd': style('下半身|上半身|上半身2|首|頭', ['%'+n for n in ('腕', 'ひじ', '手首', '足', 'ひざ', '足首')], '左', '右'),
    'maya': style('hero_root_jnt|hero_spineA_jnt|hero_spineC_jnt|hero_neckA_jnt|hero_head_jnt',
                  ['hero_%%_%s_jnt' % n for n in ('shoulder', 'elbow', 'wrist', 'hip', 'knee', 'ankle')], 'lf', 'rt'),
    'vrchat': style('Hips|Spine|Chest|Neck|Head', ['% '+n for n in ('arm', 'elbow', 'wrist', 'leg', 'knee', 'ankle')], 'Left', 'Right'),
    'reallusion': style('CC_Base_Hip|CC_Base_Waist|CC_Base_Spine02|CC_Base_NeckTwist01|CC_Base_Head',
                        ['CC_Base_%_'+n for n in ('Upperarm', 'Forearm', 'Hand', 'Thigh', 'Calf', 'Foot')]),
    'numbered': ['Bone.%03d' % i for i in range(17)],
    'nameless': [None]*17,
}


def body(path, names='mixamo', **more):
    table = {'skel_'+s: n for s, n in zip(F.STEMS, STYLES[names])}
    return F.model(path, rename=lambda n: table.get(n.lower(), None if names == 'nameless' else 'helper_'+n[-2:]), **more)


def opened(path):
    raw = path.read_bytes()
    n = struct.unpack_from('<I', raw, 12)[0]
    return json.loads(raw[20:20+n]), bytearray(raw[28+n:])


def saved(path, doc, data, loose=False):
    doc['buffers'] = [dict(byteLength=len(data))]
    js = json.dumps(doc).encode()
    if loose:                                                   # what older UniVRM versions write
        js += b' '*(len(js) % 4 == 0)
        assert len(js) % 4
    else:
        js += b' '*(-len(js) % 4)
        data = data+b'\0'*(-len(data) % 4)
    path.write_bytes(struct.pack('<4sII', b'glTF', 2, 28+len(js)+len(data))+struct.pack('<I4s', len(js), b'JSON')+js +
                     struct.pack('<I4s', len(data), b'BIN\0')+data)
    return path


def view(doc, data, raw):
    data += b'\0'*(-len(data) % 4)
    doc['bufferViews'].append(dict(buffer=0, byteOffset=len(data), byteLength=len(raw)))
    data += raw
    return len(doc['bufferViews'])-1


def read(path, **more):
    return C.adapt(path, W.NAMES, None, normals=[], **more)


def refused(call, *parts):
    try:
        call()
    except ValueError as error:
        assert all(p in str(error) for p in parts), error
    else:
        raise AssertionError('accepted: '+parts[0])


def same(a, b, move=1e-3, weight=1e-3):
    """pivots, points and weights of two readings of the same body"""
    assert np.abs(np.array(a[2])-b[2]).max() < move, np.abs(np.array(a[2])-b[2]).max(1)
    assert len(a[3]) == len(b[3])
    for x, y in zip(a[3], b[3]):
        assert np.abs(x[0]-y[0]).max() < move and np.array_equal(x[1], y[1])
        assert np.abs(x[3]-y[3]).max() < weight, np.abs(x[3]-y[3]).max(0)


with tempfile.TemporaryDirectory(prefix='character-intake-') as tmp:
    tmp = Path(tmp)
    plain = tmp/'plain.glb'
    body(plain)
    base = read(plain)
    assert np.abs(np.array(base[2])-F.gltf(F.main_joints('fr1'))).max() < 1e-4

    # ---- how the file is laid out
    doc, data = opened(plain)
    same(read(saved(tmp/'loose.glb', doc, bytes(data[:len(data)-0]), loose=True)), base)
    raw = plain.read_bytes()
    (tmp/'zeros.glb').write_bytes(raw+b'\0\0')
    same(read(tmp/'zeros.glb'), base)
    for bad, text in ((raw[:-9], 'truncated GLB'), (raw+b'more', 'extra data'), (b'glTX'+raw[4:], 'expected GLB v2'),
                      (raw[:16]+b'JUNK'+raw[20:], 'invalid GLB chunk')):
        (tmp/'bad.glb').write_bytes(bad)
        refused(lambda: read(tmp/'bad.glb'), text)
    for name, text in (('KHR_draco_mesh_compression', 'without compression'), ('EXT_meshopt_compression', 'without compression'),
                       ('KHR_texture_basisu', 'KTX2'), ('ACME_secret_mesh', 'ACME_secret_mesh')):
        refused(lambda: read(saved(tmp/'ext.glb', dict(doc, extensionsRequired=[name]), bytes(data))), text)

    # ---- small integers for points, pictures and weights
    doc, data = opened(plain)
    doc['extensionsRequired'] = ['KHR_mesh_quantization']
    for prim in doc['meshes'][0]['primitives']:
        at = prim['attributes']
        for key, kind, top in (('POSITION', 5122, 32767), ('NORMAL', 5120, 127), ('TEXCOORD_0', 5123, 65535), ('WEIGHTS_0', 5121, 255)):
            acc = doc['accessors'][at[key]]
            seen = doc['bufferViews'][acc['bufferView']]
            wide = {'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[acc['type']]
            values = np.frombuffer(bytes(data), '<f4', acc['count']*wide, seen['byteOffset']).reshape(-1, wide)
            small = np.round(values*top)
            if key == 'WEIGHTS_0':
                small[:, 0] += top-small.sum(1)
            step = {5122: 2, 5123: 2, 5120: 1, 5121: 1}[kind]
            pad = -wide*step % 4//step
            small = np.pad(small, ((0, 0), (0, pad))).astype({5122: '<i2', 5123: '<u2', 5120: 'i1', 5121: 'u1'}[kind])
            v = view(doc, data, small.tobytes())
            doc['bufferViews'][v]['byteStride'] = small.shape[1]*step
            acc.update(bufferView=v, componentType=kind, normalized=True)
            acc.pop('min', None), acc.pop('max', None)
    same(read(saved(tmp/'small.glb', doc, bytes(data))), base, 1e-3, .006)

    # ---- pictures: WebP, too large, and maps a character has no place for
    doc, data = opened(plain)
    out = io.BytesIO()
    first = doc['bufferViews'][doc['images'][0]['bufferView']]
    picture = Image.open(io.BytesIO(bytes(data[first['byteOffset']:first['byteOffset']+first['byteLength']]))).convert('RGB')
    picture.save(out, 'WEBP', lossless=True)
    doc['images'] = [dict(bufferView=view(doc, data, out.getvalue()), mimeType='image/webp'),
                     dict(bufferView=view(doc, data, b'not a picture'), mimeType='image/ktx2')]
    doc['textures'] = [dict(extensions=dict(EXT_texture_webp=dict(source=0))), dict(source=1)]
    doc['materials'][0]['normalTexture'] = dict(index=1)
    doc['extensionsRequired'] = ['EXT_texture_webp']
    j, b, *_ = read(saved(tmp/'webp.glb', doc, bytes(data)))
    seen = j['bufferViews'][j['images'][0]['bufferView']]
    got = Image.open(io.BytesIO(b[seen['byteOffset']:seen['byteOffset']+seen['byteLength']]))
    assert got.format == 'PNG' and np.array_equal(np.asarray(got.convert('RGB')), np.asarray(picture))
    doc, data = opened(plain)
    out = io.BytesIO()
    Image.new('RGB', (9000, 60), (200, 30, 40)).save(out, 'PNG')
    doc['images'] = [dict(bufferView=view(doc, data, out.getvalue()), mimeType='image/jpeg')]
    j, b, *_ = read(saved(tmp/'large.glb', doc, bytes(data)))
    seen = j['bufferViews'][j['images'][0]['bufferView']]
    got = Image.open(io.BytesIO(b[seen['byteOffset']:seen['byteOffset']+seen['byteLength']]))
    assert max(got.size) <= 8192 and got.getpixel((5, 5)) == (200, 30, 40)

    # ---- many pictures, huge pictures, and the same picture named many times
    doc, data = opened(plain)
    def png(size, colour=(200, 30, 40)):
        out = io.BytesIO()
        Image.new('RGB', size, colour).save(out, 'PNG', compress_level=1)
        return out.getvalue()
    one = view(doc, data, png((9000, 60)))
    doc['images'] = [dict(bufferView=one, mimeType='image/png') for _ in range(300)]
    doc['textures'] = [dict(source=i) for i in range(300)]
    doc['materials'] = [dict(pbrMetallicRoughness=dict(baseColorTexture=dict(index=i))) for i in range(300)]
    big = saved(tmp/'many.glb', doc, bytes(data))
    refused(lambda: read(big), 'more than 256 colour pictures')
    doc['materials'] = doc['materials'][:200]
    j, b, *_ = read(saved(tmp/'same.glb', doc, bytes(data)))
    assert len({j['images'][i]['bufferView'] for i in range(200)}) == 1 and len(b) < len(data)+400000, 'one picture, kept once'
    doc, data = opened(plain)
    doc['images'] = [dict(bufferView=view(doc, data, png((8200, 8200))), mimeType='image/png')]
    refused(lambda: read(saved(tmp/'huge.glb', doc, bytes(data))), 'larger than 8192 x 8192')

    # ---- older gloss materials keep their picture; a glTF needs only the files a character uses
    doc, data = opened(plain)
    spec = doc['materials'][0].pop('pbrMetallicRoughness')
    doc['materials'][0]['extensions'] = dict(KHR_materials_pbrSpecularGlossiness=dict(diffuseTexture=spec['baseColorTexture']))
    first = doc['bufferViews'][doc['images'][0]['bufferView']]
    (tmp/'beside').mkdir()
    (tmp/'beside/skin.png').write_bytes(bytes(data[first['byteOffset']:first['byteOffset']+first['byteLength']]))
    (tmp/'beside/body.bin').write_bytes(bytes(data))
    doc['images'] = [dict(uri='skin.png'), dict(uri='never copied.png')]
    doc['textures'] = [dict(source=0), dict(source=1)]
    doc['materials'][0]['normalTexture'] = dict(index=1)
    doc['buffers'] = [dict(byteLength=len(data), uri='body.bin')]
    (tmp/'beside/body.gltf').write_text(json.dumps(doc))
    used = {}
    (tmp/'packed.glb').write_bytes(local_gltf.pack(tmp/'beside/body.gltf', used))
    assert set(used) == {hashlib.sha256(n.encode()).hexdigest() for n in ('skin.png', 'body.bin')}
    j, b, *_ = got = read(tmp/'packed.glb')
    same(got, base)
    seen = j['bufferViews'][j['images'][0]['bufferView']]
    assert b[seen['byteOffset']:seen['byteOffset']+seen['byteLength']] == (tmp/'beside/skin.png').read_bytes()
    (tmp/'beside/skin.png').unlink()
    refused(lambda: local_gltf.pack(tmp/'beside/body.gltf'), 'skin.png')
    print('PASS many, huge and repeated pictures, gloss materials, a glTF without its normal map')

    # ---- a picture that is moved, scaled and turned on the model, as the glTF extension draws it (counter-clockwise)
    doc, data = opened(plain)
    move, size, angle = (.3, -.2), (2., .5), .7
    doc['materials'][0]['pbrMetallicRoughness']['baseColorTexture']['extensions'] = dict(
        KHR_texture_transform=dict(offset=list(move), scale=list(size), rotation=angle))
    doc['extensionsUsed'] = ['KHR_texture_transform']
    got = read(saved(tmp/'turned.glb', doc, bytes(data)))
    for x, y in zip(got[3], base[3]):
        u, v = (y[2].astype(float)*size).T
        want = np.stack([np.cos(angle)*u+np.sin(angle)*v+move[0], -np.sin(angle)*u+np.cos(angle)*v+move[1]], 1)
        off = x[2]-want
        assert np.abs(off-np.round(off[:1])).max() < 1e-5, np.abs(off).max()    # (whole pictures further is the same place)
    print('PASS a moved, scaled and turned picture')

    # ---- bone names of every common tool, and none at all
    for name in STYLES:
        body(tmp/(name+'.glb'), name)
        got = read(tmp/(name+'.glb'))
        same(got, base, 1e-3, 1e-3)
        assert 'placed_joints' not in got[5], (name, got[5])
    # Reallusion's neck is two bones, NeckTwist01 and NeckTwist02: skin on the second one stays with the neck
    table = {'skel_'+s: n for s, n in zip(F.STEMS, STYLES['reallusion'])} | {'upper_neck': 'CC_Base_NeckTwist02'}
    F.model(tmp/'neck.glb', rename=lambda n: table.get(n.lower(), 'helper_'+n[-2:]),
            extra=[('upper_neck', 'SKEL_Neck1', (0, .01, .5), [('upper_neck', 1.)])])
    ring = [w[np.abs(p-F.gltf((0, .01, .5))).max(1) < .03] for p, _, _, w, _ in read(tmp/'neck.glb')[3]]
    assert sum(map(len, ring)) and all(np.all(w[:, W.NAMES.index('Neck')] == 1) for w in ring)
    obj = C.prepare(tmp/'nameless.glb')
    assert obj.w.shape[1] == 17 and len(obj.faces) == sum(len(a[1]) for a in base[3])
    print('PASS loose files, small integers, WebP and oversized pictures,', len(STYLES), 'naming styles')

    # ---- a rig without neck, hands and feet: the joints are placed, not refused
    doc, data = opened(plain)
    gone = {'mixamorig:'+n for n in ('Neck', 'LeftHand', 'RightHand', 'LeftFoot', 'RightFoot')}
    skin = doc['skins'][0]
    acc = doc['accessors'][skin['inverseBindMatrices']]
    start = doc['bufferViews'][acc['bufferView']]['byteOffset']
    ibm = np.frombuffer(bytes(data), '<f4', 16*acc['count'], start).reshape(-1, 16)
    names = [doc['nodes'][i].get('name') for i in skin['joints']]
    keep = [k for k, n in enumerate(names) if n not in gone]
    parent = {c: i for i, n in enumerate(doc['nodes']) for c in n.get('children', [])}
    turn = {}
    for k, i in enumerate(skin['joints']):
        while doc['nodes'][i].get('name') in gone:
            i = parent[i]
        turn[k] = [skin['joints'][q] for q in keep].index(i)
    for prim in doc['meshes'][0]['primitives']:
        a = doc['accessors'][prim['attributes']['JOINTS_0']]
        s = doc['bufferViews'][a['bufferView']]['byteOffset']
        old = np.frombuffer(bytes(data), '<u2', a['count']*4, s)
        a['bufferView'] = view(doc, data, np.vectorize(turn.get)(old).astype('<u2').tobytes())
    for i, n in enumerate(doc['nodes']):
        if n.get('name') in gone:
            n['name'] = 'end_%d' % i
    fresh = view(doc, data, ibm[keep].tobytes())
    acc.update(bufferView=fresh, count=len(keep))
    skin['joints'] = [skin['joints'][k] for k in keep]
    got = read(saved(tmp/'few.glb', doc, bytes(data)))
    assert set(got[5]['placed_joints']) == {'Neck', 'Hand_L', 'Hand_R', 'Foot_L', 'Foot_R'}, got[5]
    assert np.abs(np.array(got[2])-base[2]).max() < .12
    C.prepare(tmp/'few.glb')
    print('PASS a rig without neck, hands and feet')

    # ---- parts that are not on the skeleton
    doc, data = opened(plain)

    def loose(points, faces, at=None, **node):
        """an unskinned object, hung under a bone when `at` is given"""
        p = np.asarray(points, '<f4')
        v, i = view(doc, data, p.tobytes()), view(doc, data, np.asarray(faces, '<u4').tobytes())
        doc['accessors'] += [dict(bufferView=v, componentType=5126, count=len(p), type='VEC3', min=p.min(0).tolist(), max=p.max(0).tolist()),
                             dict(bufferView=i, componentType=5125, count=len(np.ravel(faces)), type='SCALAR')]
        k = len(doc['accessors'])
        doc['meshes'].append(dict(primitives=[dict(attributes=dict(POSITION=k-2), indices=k-1, material=0)]))
        doc['nodes'].append(dict(mesh=len(doc['meshes'])-1, **node))
        if at is None:
            doc['scenes'][0]['nodes'].append(len(doc['nodes'])-1)
        else:
            next(n for n in doc['nodes'] if n.get('name') == at).setdefault('children', []).append(len(doc['nodes'])-1)
    tetra = np.array([[0, 0, 0], [.05, 0, 0], [0, .05, 0], [0, 0, .05]])
    sides = [[0, 2, 1], [0, 1, 3], [0, 3, 2], [1, 2, 3]]
    loose(tetra, sides, 'mixamorig:LeftHand', name='Watch', translation=[.01, 0, 0])
    loose(np.array([[-9, -1.1, -9], [9, -1.1, -9], [9, -1.1, 9], [-9, -1.1, 9]]), [[0, 1, 2], [0, 2, 3]], name='Ground')
    got = read(saved(tmp/'parts.glb', doc, bytes(data)))
    assert got[5]['left_out'] == ['Ground'] and got[5]['brought_along'] == ['Watch'], got[5]
    assert len(got[3]) == len(base[3])+1
    p, tri, _, w, _ = got[3][-1]
    assert len(tri) == 4 and np.all(w[:, W.NAMES.index('Hand_L')] == 1)
    assert np.abs(p.min(0)-base[2][W.NAMES.index('Hand_L')]-[.01, 0, 0]).max() < 1e-4
    print('PASS a watch under the hand bone comes along, the ground stays out')

    # ---- see-through pictures are cut along their edge
    doc, data = opened(plain)
    hole = np.zeros((64, 64, 4), 'u1')
    hole[:, :, :3] = 180
    hole[:, 32:, 3] = 255                                       # the left half of the picture is glass
    out = io.BytesIO()
    Image.fromarray(hole).save(out, 'PNG')
    doc['images'] = [dict(bufferView=view(doc, data, out.getvalue()), mimeType='image/png')]
    whole = sum(np.linalg.norm(np.cross(a[0][a[1][:, 1]]-a[0][a[1][:, 0]], a[0][a[1][:, 2]]-a[0][a[1][:, 0]]), axis=1).sum() for a in base[3])
    for mode in ('MASK', 'BLEND'):
        doc['materials'][0]['alphaMode'] = mode
        got = read(saved(tmp/'mask.glb', doc, bytes(data)))
        kept = sum(np.linalg.norm(np.cross(a[0][a[1][:, 1]]-a[0][a[1][:, 0]], a[0][a[1][:, 2]]-a[0][a[1][:, 0]]), axis=1).sum() for a in got[3])
        assert abs(kept/whole-.5) < .03, (mode, kept/whole)
        middle = np.concatenate([a[2][a[1]].mean(1)[:, 0] for a in got[3]]) % 1
        assert np.all((middle > .48) | (middle < .02)) and got[0]['materials'][0]['alphaMode'] == 'OPAQUE'
    hole[:, :, 3] = 0
    out = io.BytesIO()
    Image.fromarray(hole).save(out, 'PNG')
    doc['images'] = [dict(bufferView=view(doc, data, out.getvalue()), mimeType='image/png')]
    refused(lambda: read(saved(tmp/'glass.glb', doc, bytes(data))), 'every part is see-through')
    print('PASS cut-out and glass materials')

# ---- a heavy mesh comes down to size, face and hands last, seams and edges closed
n, m = 150, 121
u, v = np.meshgrid(np.linspace(0, 1, m), np.linspace(0, 1, n))
angle = 2*np.pi*u
r = .15+.02*np.sin(9*angle)*np.sin(14*v)
p = np.stack([r*np.cos(angle), 1.8*v, r*np.sin(angle)], -1).reshape(-1, 3)
p[m-1::m] = p[::m]                                              # the picture seam: two copies of the same points
k = np.arange((n-1)*m).reshape(n-1, m)[:, :-1].ravel()
tri = np.vstack([np.c_[k, k+m, k+1], np.c_[k+1, k+m, k+m+1]])
w = np.zeros((len(p), 17))
w[np.arange(len(p)), np.where(v.ravel() > .85, 4, 0)] = 1
uv = np.stack([u.ravel(), v.ravel()], 1)
cap = 9000
(out,), _, (shade,) = simplify.reduce([(p, tri, uv, w, 0)], [None], [p.copy()], cap)
q, f, t = out[:3]
assert cap*.97 < len(f) <= cap and np.array_equal(shade, q)
rows = {tuple(x) for x in np.round(np.hstack([p, uv]), 9)}
assert all(tuple(x) in rows for x in np.round(np.hstack([q, t]), 9)), 'a point that never existed'


def rims(points, faces):
    _, same_place = np.unique(np.round(points, 6), axis=0, return_inverse=True)
    e = np.sort(same_place.ravel()[faces][:, [0, 1, 1, 2, 2, 0]].reshape(-1, 2), 1)
    e, many = np.unique(e, axis=0, return_counts=True)
    assert many.max() == 2
    return e[many == 1], same_place.ravel()


edge, at = rims(q, f)
height = np.zeros(at.max()+1)
height[at] = q[:, 1]
assert np.all(np.isin(np.round(height[edge], 6), (0, 1.8))), 'the seam opened'
(even,), _, _ = simplify.reduce([(p, tri, uv, np.eye(17)[np.zeros(len(p), int)], 0)], [None], [p.copy()], cap)
head, usual = ((a[0][a[1]][:, :, 1].mean(1) > .85*1.8).sum() for a in (out, even))
assert head > 1.3*usual, ('the head keeps more of its detail than the rest', head, usual)
slide = np.abs(t[:, 1]*1.8-q[:, 1]).max()
assert slide < 1e-6
middle, centre = q[f].mean(1), t[f].mean(1)
assert np.abs(np.hypot(middle[:, 0], middle[:, 2])-(.15+.02*np.sin(9*2*np.pi*centre[:, 0])*np.sin(14*centre[:, 1]))).max() < .006
print('PASS a mesh of', len(tri), 'triangles brought down to', len(f))

# ---- what fits stays as it is; what does not fit is thinned step by step until it goes in
with tempfile.TemporaryDirectory(prefix='character-intake-') as tmp:
    tmp = Path(tmp)
    F.model(tmp/'fine.glb', dense=62000)
    whole = read(tmp/'fine.glb', finished=False)
    count = sum(len(a[1]) for a in whole[3])
    assert 60000 < count <= 65535 and 'simplified' not in whole[5], (count, whole[5])
    thin = read(tmp/'fine.glb', cap=40000)
    assert sum(len(a[1]) for a in thin[3]) <= 40000 and thin[5]['simplified'][0] == count
    F.model(tmp/'over.glb', dense=70000)
    assert read(tmp/'over.glb')[5]['simplified'][1] <= simplify.TRIANGLES
    import pack
    tried = []

    def build(path, sex, src, out, *, prepared):
        tried.append(len(prepared.faces))
        (out/'part').mkdir(parents=True)                        # a second try finds an empty place
        if len(tried) < 3:
            raise W.MeshBudgetExceeded('too much')
        raise RuntimeError('far enough')
    real, W.build = W.build, build
    try:
        pack.convert(tmp/'fine.glb', None, tmp, None)
    except RuntimeError:
        pass
    W.build = real
    assert len(tried) == 3 and tried[0] == count and tried[0] > tried[1] > tried[2], tried
print('PASS a model that fits stays whole, one that does not is thinned in steps', tried)

# ---- a refusal always gives a reason: our own words as they are, a clear sentence for a file that does not add up


def said(call):
    try:
        call()
    except Exception as error:                                 # as pack.py does it
        return pack.reason(error)
    raise AssertionError('accepted')


damaged = 'this file is damaged or not written to the standard. Open it in Blender and export it again ('
with tempfile.TemporaryDirectory(prefix='character-intake-') as tmp:
    tmp = Path(tmp)
    body(tmp/'plain.glb')
    doc, data = opened(tmp/'plain.glb')
    for change, text in ((lambda d: d['textures'][0].update(source=[]), damaged+'TypeError unhashable'),
                         (lambda d: d.update(nodes={'a': 1}), damaged+'AttributeError '),
                         (lambda d: d['meshes'][0]['primitives'][0]['attributes'].update(POSITION=[]), 'invalid index')):
        broken = json.loads(json.dumps(doc))
        change(broken)
        words = said(lambda: read(saved(tmp/'broken.glb', broken, bytes(data))))
        assert words.startswith(text) and not set(words) & set('/\\\n') and len(words) < 180, words
    # a check of ours that stands on one line with its condition: its words stay, no talk of a damaged file
    broken = dict(doc, images=[dict(uri='skin.png')], buffers=[dict(byteLength=len(data), uri='body.bin')])
    (tmp/'body.bin').write_bytes(bytes(data))
    (tmp/'body.gltf').write_text(json.dumps(broken))
    assert said(lambda: local_gltf.pack(tmp/'body.gltf')) == 'Missing glTF file: skin.png'
    source = (ROOT/'tools/characters/tools/local_gltf.py').read_text(encoding='utf-8')
    assert "except FileNotFoundError as e:raise ValueError('Missing glTF file: '" in source, 'this check has to stand on one line'

    def silent():
        pack.require(False, '')
    assert said(silent) == 'model or texture validation failed'
    assert said(lambda: (tmp/'nowhere').read_bytes()).startswith('[Errno 2]')
print('PASS every refusal has a reason')

# ---- a busy picture (knit, glitter, camouflage) loses fine colour in the game's format; that is no reason to refuse it
with tempfile.TemporaryDirectory(prefix='character-intake-') as tmp:
    dice = np.random.default_rng(4)
    noise = (dice.integers(30, 200, (T.SIZE, T.SIZE, 1))+dice.integers(0, 56, (T.SIZE, T.SIZE, 3))).astype('u1')
    words = io.StringIO()
    with contextlib.redirect_stdout(words):
        result = T.write_diffuse(noise, Path(tmp))
    assert 12 < result['psnr_db'] < 30 and 'Fine colour detail of this texture is softened' in words.getvalue(), (result, words.getvalue())
print('PASS a busy picture is softened, not refused (%.0f dB)' % result['psnr_db'])

# ---- arms that hang, reach forward or are bent come to the side as rigid pieces; other poses are left to align_arms
def arm(upper, fore):
    """joints and skin of a body whose arms point along `upper` and `fore` (left side; the right one is mirrored)"""
    joints = np.zeros((17, 3))
    points, load = [], []
    for start, side in ((5, 1), (8, -1)):
        at = np.array([.17*side, 0, .4])
        for k, (d, long) in enumerate(((upper, .25), (fore, .24), (fore, .1))):
            d = np.array(d, float)*[side, 1, 1]/np.linalg.norm(d)
            joints[start+k] = at
            points.append(at+np.linspace(.03, long-.03, 9)[:, None]*d)
            load.append(np.eye(17)[np.full(9, start+k)])
            at = at+d*long
    trunk = np.random.default_rng(3).uniform(-.1, .1, (50, 3))
    return SimpleNamespace(v=np.vstack([*points, trunk]), w=np.vstack([*load, np.eye(17)[np.full(50, 2)]]), joints=joints, credit={}), trunk


for upper, fore in (((.02, 0, -1), (.02, 0, -1)), ((.7, 0, -.7), (.05, -1, .3)), ((.1, -1, -.2), (.1, -1, -.2)), ((.02, .1, -1), (0, -1, .1))):
    obj, trunk = arm(upper, fore)
    before = obj.v.copy()
    turned = C.pose_arms(obj)
    assert turned == ['Arm_L', 'Arm_R'], turned
    C.align_arms(obj)
    for start, side in ((5, 1), (8, -1)):
        d = np.diff(obj.joints[start:start+3], axis=0)
        assert np.allclose(np.linalg.norm(d, axis=1), (.25, .24))
        assert np.allclose(d/np.linalg.norm(d, axis=1)[:, None], [side*np.sin(np.radians(40)), 0, -np.cos(np.radians(40))], atol=2e-3), (upper, d)
    assert np.allclose(obj.v[-50:], trunk)
    for k in range(6):                                          # every piece keeps its size
        a, b = before[9*k:9*k+9], obj.v[9*k:9*k+9]
        assert np.allclose(np.linalg.norm(a-a[0], axis=1), np.linalg.norm(b-b[0], axis=1))
for upper, fore in (((1, 0, 0), (1, 0, 0)), ((.6, .1, -.7), (.6, -.2, -.7))):
    obj, _ = arm(upper, fore)
    before = obj.v.copy()
    assert C.pose_arms(obj) == [] and np.array_equal(obj.v, before)
from tools import finished  # noqa: E402
body = SimpleNamespace(sex='fr1', V=np.array([[0, 0, -1.], [0, 0, .7], [0, 0, .46]]), part=np.array([0, 0, 2]))
assert np.array_equal(W.target_joints(body)[5:], finished.rest('fr1')[5:])
W.LIMBS_ON_JOINTS = False                                      # pack.py without --limbs-on-joints: the places of 0.41.2
old = W.target_joints(body)
W.LIMBS_ON_JOINTS = True
assert np.allclose(old[5:8], [[.165, .002, .367], [.34, .002, .197], [.482, -.124, .038]]) and np.array_equal(old[:5], W.target_joints(body)[:5])
print('PASS hanging, reaching and bent arms, and limbs on the joints of the game')
