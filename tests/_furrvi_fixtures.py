"""Made-up FurrVI Studio Workshop projects and VicePeds characters, written from the formats alone.

No game data and no file of either program: the bodies are tubes on a skeleton with round numbers.
"""
import hashlib
import json
import struct

import numpy as np

import _garment_fixtures as f

# joint: (joint above it, place from there) in metres, y up, z forward, the wearer's left on +x
JOINTS = {
    'Pelvis': (None, (0, -.03, 0)), 'Spine0': ('Pelvis', (0, .01, -.01)), 'Spine5': ('Spine0', (0, .35, -.05)),
    'Neck1': ('Spine5', (0, .14, .05)), 'Head': ('Neck1', (0, .09, .03)),
}
for side, x in (('L', 1), ('R', -1)):
    JOINTS |= {side+'_UpperArm': ('Spine5', (.17*x, .04, .03)), side+'_Forearm': (side+'_UpperArm', (.21*x, -.19, .03)),
               side+'_Hand': (side+'_Forearm', (.15*x, -.15, .15)), side+'_Thigh': ('Pelvis', (.09*x, -.08, .01)),
               side+'_Calf': (side+'_Thigh', (.03*x, -.43, -.01)), side+'_Foot': (side+'_Calf', (.03*x, -.42, -.06))}


def places():
    at = {}
    for name, (up, off) in JOINTS.items():
        at[name] = np.array(off, float)+(at[up] if up else 0)
    return at


def ring(centres, radius, shares, column, normal_up=False):
    """a tube through `centres`; per centre [(joint, share)...]"""
    c = np.asarray(centres, float)
    pos, nrm, uv, joints, weights, idx = [], [], [], [], [], []
    for i in range(len(c)):
        d = c[min(i+1, len(c)-1)]-c[max(i-1, 0)]
        d /= np.linalg.norm(d)
        side = np.cross(d, [0, 0, 1]) if abs(d[2]) < .9 else np.cross(d, [1, 0, 0])
        side /= np.linalg.norm(side)
        other = np.cross(d, side)
        for q in range(13):
            a = 2*np.pi*q/12
            r = side*np.cos(a)+other*np.sin(a)
            pos.append(c[i]+r*radius)
            nrm.append(r)
            uv.append((q/12, i/max(1, len(c)-1)))
            row = [(column[n], w) for n, w in shares[i]]+[(0, 0.)]*4
            joints.append([k for k, _ in row[:4]])
            weights.append([w for _, w in row[:4]])
    for i in range(len(c)-1):
        for q in range(12):
            a, b = i*13+q, i*13+q+1
            idx += [a, b, a+13, b, b+13, a+13]
    return dict(pos=np.array(pos, '<f4'), nrm=np.array(nrm, '<f4'), uv=np.array(uv, '<f4'), joints=np.array(joints, '<u2'),
                weights=np.array(weights, '<f4'), idx=np.array(idx, '<u4'))


def tubes(names, shirt=False):
    at = places()
    column = {n: i for i, n in enumerate(names)}

    def have(n):
        while n not in column:
            n = JOINTS[n][0]
        return n

    def limb(chain, radius):
        spots, shares = [], []
        for a, b in zip(chain, chain[1:]):
            for t in np.linspace(0, 1, 6)[:-1]:
                hand = max(0., (t-.6)/.4)*.5
                spots.append(at[a]*(1-t)+at[b]*t)
                shares.append([(have(a), 1-hand), (have(b), hand)])
        return ring(spots+[at[chain[-1]]], radius, shares+[[(have(chain[-1]), 1.)]], column)
    low, high = at['Pelvis'][1]-.07, at['Spine5'][1]+.17
    parts = [ring([(0, y, 0) for y in np.linspace(low, high, 9)], .17 if shirt else .15,
                  [[(have('Pelvis'), 1-t), (have('Spine5'), t)] for t in np.linspace(0, 1, 9)], column)]
    if not shirt:
        parts.append(ring([(0, y, .02) for y in np.linspace(.56, .71, 5)], .08, [[(have('Head'), 1.)]]*5, column))
    for s in 'LR':
        parts.append(limb([s+'_UpperArm', s+'_Forearm', s+'_Hand'], .055 if shirt else .04))
        if not shirt:
            parts.append(limb([s+'_Thigh', s+'_Calf', s+'_Foot'], .06))
            foot = at[s+'_Foot']
            parts.append(ring([foot+[0, -.04, .1*t] for t in np.linspace(0, 1, 4)], .04, [[(have(s+'_Foot'), 1.)]]*4, column))
    return parts


def skeleton(g, names, prefix='SKEL_'):
    """joint nodes with their place from the joint above them that is in the file, and the skin"""
    at = places()
    first = len(g.doc['nodes'])
    number = {n: first+i for i, n in enumerate(names)}
    roots = []
    for n in names:
        up = JOINTS[n][0]
        while up and up not in number:
            up = JOINTS[up][0]
        g.node(name=prefix+n, translation=[round(float(v), 6) for v in at[n]-(at[up] if up else 0)])
        if up:
            g.doc['nodes'][number[up]].setdefault('children', []).append(number[n])
        else:
            roots.append(number[n])
    ibm = np.stack([np.r_[np.eye(4)[:3].ravel(), -at[n], 1.].reshape(4, 4) for n in names]).astype('<f4')
    v = g.view(ibm.tobytes())
    g.doc['accessors'].append(dict(bufferView=v, componentType=5126, count=len(names), type='MAT4'))
    g.doc['skins'] = [dict(joints=[number[n] for n in names], inverseBindMatrices=len(g.doc['accessors'])-1, skeleton=roots[0])]
    return roots


def body_glb(drop=('Spine0',), title='body_lod0_model0', skin='body_skin', extras=None):
    """like FurrVI Studio's compiler: only the joints that carry skin, one mesh, pictures inside"""
    g = f.Gltf()
    names = [n for n in JOINTS if n not in drop]
    roots = skeleton(g, names)
    g.doc['skins'][0]['name'] = skin
    paint = g.material('body_m0_skin', texture=g.image(f.shirt_texture(), 'image/png'))
    mesh = g.node(name='body', mesh=g.mesh(title, [p | dict(material=paint) for p in tubes(names)]), skin=0)
    g.doc['scenes'][0]['nodes'] = [mesh]+roots
    if extras:
        g.doc['nodes'][roots[0]]['extras'] = extras
    return g.glb()


def garment_glb():
    """like the Studio's fitted garment: one node per part of the game piece"""
    g = f.Gltf()
    names = list(JOINTS)
    roots = skeleton(g, names)
    paint = g.material('garment', texture=g.image(f.shirt_texture(), 'image/png'))
    nodes = [g.node(name='part%d' % i, mesh=g.mesh('part%d' % i, [p | dict(material=paint)]), skin=0)
             for i, p in enumerate(tubes(names, shirt=True))]
    g.doc['scenes'][0]['nodes'] = nodes+roots
    return g.glb()


def tex(w=16, h=16, entries=1):
    return struct.pack('<4sHHIII', b'FTEX', 2, 0, w, h, entries)+struct.pack('<IIffff', 0, 0, 1, 1, 0, 0)*entries+b'\x80'*(w*h*4)


def sha(b):
    return hashlib.sha256(b).hexdigest()


def write(p, data):
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_bytes(data if isinstance(data, bytes) else data.encode() if isinstance(data, str) else json.dumps(data).encode())
    return p


def body_project(folder, name='Neon Ada', who='lucia', glb=None, version=1, runtime=None, **more):
    glb = body_glb() if glb is None else glb
    write(folder/'project.json', dict(workflow='body', version=version, name=name, character=who,
                                      source=dict(path='source/ada.glb', bytes=1, sha256='0'*16), created='2026-12-21') | more)
    write(folder/'build/character.glb', glb)
    write(folder/'build/character.tex', tex())
    write(folder/'build/build.json', dict(version=1, compiler='body compile 1', ok=True,
                                          pack=dict(path='build/character.glb', bytes=len(glb), sha256=sha(glb)[:16])))
    write(folder/'build/runtime.txt', runtime if runtime is not None else
          'format=1\ncharacter=%s\nglb=build\\character.glb\ntex=build\\character.tex\n' % who)
    return folder


def garment_project(folder, name='Red Stage Shirt', host='tshirtcrop_fr1_003_slim_cc_un_short_full', who='lucia', glb=None):
    glb = garment_glb() if glb is None else glb
    write(folder/'project.json', dict(workflow='garment', name=name))
    write(folder/'fitted.glb', glb)
    write(folder/'layout.json', [dict(hostPart=0, slot=[0, 1, 2], capacity=4000)])
    write(folder/'fit.json', dict(host=dict(id=host), body=who, name=name, parts=[dict(hostPart=0, hostVertices=4000)]))
    return folder


def character(path, source=b'', name='Neon Ada', woman=True, format=None, made_sha=None, **more):
    """a VicePeds .character file with a stand-in for the finished game model, and the importer's own model"""
    parts, blob = {}, b''
    for key, data in (('model', b'M'*40), ('source', source)):
        if data:
            blob += b'\0'*(-len(blob) % 16)
            parts[key] = [len(blob), len(data), made_sha or sha(data)]
            blob += data
    head = json.dumps(dict(id='neon_ada', name=name, height=1.7, mean=[0, 0, 0], body='female' if woman else 'male', made='test',
                           parts=parts) | more).encode()
    out = struct.pack('<8sII', b'GTA6CHAR', format or (2 if woman else 1), len(head))+head
    return write(path, out+b'\0'*(-len(out) % 16)+blob)
