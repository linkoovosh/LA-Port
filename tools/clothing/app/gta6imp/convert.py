"""Foreign model (glTF/GLB, OBJ, FBX, VRM) -> GTA VI clothing drawable, written into an existing item's slots.

Pipeline (garment): load -> units + axis -> fit to the body (the target item's own shell, per sex) ->
split triangles over the target's geometries -> per-vertex attributes from the target (skin weights, colours,
regions, tangent frame) -> UVs -> encode (re-fitted quantiser) -> meshlet index buffer -> writer (W3 path).

Proven offline (tools/wcheck, SixNG re-read): the writer round trip for new vertex/index counts (W3).
Everything about how the GAME uses the transferred attributes is a GUESS settled by T-I4 (kit/TESTS-import.md):
  G3  +y = the back of the body in this mesh space (FRONT='-y'); switch --front +y.
  G5  a re-fitted quantiser is enough; switch --keep-quantiser (clamp into the original box instead).
  G6  skin weights from the nearest target vertex; switch --weights tri (barycentric on the nearest triangle).
  G7  the item's own material/texture stays; uv0 takes the model's UVs (--uv model), or the sweatshirt's
      (--uv nearest), or one texel (--uv flat = a flat colour picked from the sweatshirt texture).
  G8  a target geometry that gets no triangles keeps 3 vertices and 1 zero-area triangle (--empty degenerate);
      switch --empty keep (leave that original part as it was).
  G9  normal word bits 20-30, joint word bits 12-31, slot 19 and colour/region streams: copied from the nearest
      target vertex (their meaning is unknown; the originals carry non-zero values).
Texture: NOT replaced (no texture dictionary writer yet); see HANDOVER 'converter' for the plan.
"""
import json
import os
import struct
import subprocess
import tempfile

import numpy as np
from scipy.spatial import cKDTree

from . import drawable as D
from . import writer as W

BLENDER = os.environ.get('GTA6IMP_BLENDER', 'blender')
BLENDER_SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools', 'blender_fbx2glb.py')
MAX_NV = 65535      # meshlet remap is u16
MAX_NTRI = 65535    # geometry holder triangle count is u16


# ------------------------------------------------------------------ loading

def glb_json(path):
    """The JSON chunk of a .glb/.vrm (or a .gltf file's JSON). Pure parsing, no code from the file runs."""
    with open(path, 'rb') as f:
        head = f.read(12)
        if head[:4] != b'glTF':
            f.seek(0)
            return json.loads(f.read().decode('utf-8'))
        n, kind = struct.unpack('<II', f.read(8))
        if kind != 0x4E4F534A:
            raise ValueError('first GLB chunk is not JSON')
        return json.loads(f.read(n).decode('utf-8'))


def fbx_to_glb(path, out_dir):
    """FBX -> GLB through Blender headless (factory settings, no add-ons from the user profile, no scripts
    from the file: Blender's FBX importer does not run embedded code)."""
    os.makedirs(out_dir, exist_ok=True)
    out = os.path.join(out_dir, os.path.splitext(os.path.basename(path))[0] + '.glb')
    cmd = [BLENDER, '-b', '--factory-startup', '--disable-autoexec', '-noaudio', '--python-exit-code', '1',
           '-P', BLENDER_SCRIPT, '--', os.path.abspath(path), out]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=600, cwd=out_dir,
                       env={'PATH': '/usr/bin:/bin', 'HOME': out_dir, 'BLENDER_USER_SCRIPTS': out_dir})
    if r.returncode != 0 or not os.path.exists(out):
        raise RuntimeError('blender fbx->glb failed:\n' + r.stdout[-2000:] + r.stderr[-2000:])
    return out


def load_model(path, fmt=None, work_dir=None, part=None, gta5_front='-y'):
    """-> dict(V Nx3 glTF space (Y up, front +Z), F Mx3, N Nx3, UV Nx2 or None, meta).
    GTA V add-on clothes (.ydd/.ydr/.yft, RSC7) go through gta5.py: part picks the drawable (name, hash, 'all')."""
    fmt = (fmt or os.path.splitext(path)[1][1:]).lower()
    if fmt in ('ydd', 'ydr', 'yft'):
        from . import gta5
        return gta5.load(path, part=part, front=gta5_front, fmt=fmt)
    import trimesh
    meta = dict(format=fmt, source=os.path.basename(path))
    if fmt == 'fbx':
        work_dir = work_dir or tempfile.mkdtemp(prefix='fbx2glb-')
        path = fbx_to_glb(path, work_dir)
        meta['via'] = 'blender ' + os.path.basename(path)
        fmt = 'glb'
    if fmt == 'vrm':
        js = glb_json(path)
        ext = js.get('extensions', {})
        meta['vrm'] = '0.x' if 'VRM' in ext else ('1.0' if 'VRMC_vrm' in ext else 'unknown')
        m = ext.get('VRM', {}).get('meta', {}) or ext.get('VRMC_vrm', {}).get('meta', {})
        meta['vrm_licence'] = m.get('licenseName') or m.get('licenseUrl') or m.get('otherLicenseUrl')
        with open(path, 'rb') as f:
            scene = trimesh.load(f, file_type='glb', force='scene', process=False)
    elif fmt in ('gltf', 'glb', 'obj'):
        scene = trimesh.load(path, force='scene', process=False)
    else:
        raise ValueError('unsupported format ' + fmt)
    Vs, Fs, Ns, UVs = [], [], [], []
    nbase = 0
    any_uv = False
    # iterate the graph directly: Scene.dump() deep-copies materials and crashes on some VRM files
    for node in scene.graph.nodes_geometry:
        T, gname = scene.graph[node]
        m = scene.geometry.get(gname)
        if m is None or not hasattr(m, 'faces') or len(m.faces) == 0:
            continue
        V = np.asarray(m.vertices, dtype=np.float64)
        V = V @ T[:3, :3].T + T[:3, 3]
        N = np.asarray(m.vertex_normals, dtype=np.float64)
        Ninv = np.linalg.inv(T[:3, :3]).T
        N = N @ Ninv.T
        N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
        uv = getattr(getattr(m, 'visual', None), 'uv', None)
        if uv is not None and len(uv) == len(V):
            any_uv = True
            uv = np.asarray(uv, dtype=np.float64)
            if fmt == 'obj':
                uv = np.stack([uv[:, 0], 1 - uv[:, 1]], 1)  # OBJ v is bottom-up; glTF/DirectX top-down
        else:
            uv = np.full((len(V), 2), np.nan)
        F = np.asarray(m.faces, dtype=np.int64)
        if np.linalg.det(T[:3, :3]) < 0:
            F = F[:, ::-1]
        Vs.append(V), Fs.append(F + nbase), Ns.append(N), UVs.append(uv)
        nbase += len(V)
    if not Vs:
        raise ValueError('no triangle meshes in ' + path)
    out = dict(V=np.concatenate(Vs), F=np.concatenate(Fs), N=np.concatenate(Ns),
               UV=np.concatenate(UVs) if any_uv else None, meta=meta)
    if out['UV'] is not None and np.isnan(out['UV']).any():
        out['UV'] = np.nan_to_num(out['UV'], nan=0.5)
    if meta.get('vrm') == '0.x':
        # VRM 0.x avatars face -Z (VRM 1.0 and glTF: +Z): turn 180 degrees about Y
        out['V'] *= (-1, 1, -1)
        out['N'] *= (-1, 1, -1)
    meta.update(nv=int(len(out['V'])), ntri=int(len(out['F'])), has_uv=out['UV'] is not None,
                bbox=[out['V'].min(0).round(4).tolist(), out['V'].max(0).round(4).tolist()])
    return out


# ------------------------------------------------------------------ axis, units, fit

def to_target_axes(V, front='-y'):
    """glTF (Y up, front +Z, +X = the model's left) -> target mesh space (Z up).
    GUESS G3: the item's front is -y (neckline evidence, wsteps.chest_target); front='+y' turns it round.
    Both maps are proper rotations, so triangle winding (CCW front, same as the originals) is kept."""
    V = np.asarray(V, dtype=np.float64)
    if front == '-y':
        return np.stack([V[:, 0], -V[:, 2], V[:, 1]], 1)
    return np.stack([-V[:, 0], V[:, 2], V[:, 1]], 1)


def unit_scale(V_up_extent):
    """Metres assumed unless the model is clearly in cm (> 20 'm' tall) or mm (> 200)."""
    if V_up_extent > 200:
        return 0.001
    if V_up_extent > 20:
        return 0.01
    return 1.0


def torso_box(P):
    """Torso box of a garment shell: x half-width from the bottom 6 cm (the hem, below the sleeves),
    y and z from the points inside that width."""
    zmin = P[:, 2].min()
    hem = P[P[:, 2] < zmin + 0.06]
    if len(hem) > 10:
        ax = np.sort(np.abs(hem[:, 0]))
        # a tucked shirt's hem sits as low as the sleeve cuffs (shop mr1_002 '_tu_': cuffs at |x| ~0.6 in the hem
        # band): keep only the cluster nearest the centre line, cut at the first |x| gap wider than 5 cm
        gap = np.where(np.diff(ax) > 0.05)[0]
        if len(gap):
            ax = ax[:gap[0] + 1]
        hw = float(np.percentile(ax, 98))
    else:
        hw = float(np.abs(P[:, 0]).max())
    T = P[np.abs(P[:, 0]) <= hw * 1.05]
    return np.array([-hw, T[:, 1].min(), zmin]), np.array([hw, T[:, 1].max(), P[:, 2].max()])


def fit(V, F, target_P, target_N, mode='box', extra_scale=1.0, offset=(0, 0, 0), push=0.005, push_reach=0.12):
    """Place model vertices (target axes) on the body.
    mode box   : one scale so the model fits the torso box's width and height, centred, top at the collar; a model
                 shallower than the torso (laid flat, like the Poly Haven life jacket: 10 cm deep after the scale,
                 torso 29 cm) also gets its depth stretched to the torso depth (GUESS: garments are modelled
                 either worn or flat; a stretched flat garment reads as worn after the push-out)
    mode height: scale to the torso height only
    mode none  : keep size (after units), centre + collar only
    push       : afterwards every vertex within `push_reach` of the item's shell that is inside it (or closer
                 than `push` in front of it) is moved out along the shell normal to `push` (keeps it out of
                 the body, which sits inside the shell)."""
    lo, hi = torso_box(target_P)
    mlo, mhi = V.min(0), V.max(0)
    ext, mext = hi - lo, np.maximum(mhi - mlo, 1e-9)
    if mode == 'box':
        s = min(ext[0] / mext[0], ext[2] / mext[2])
    elif mode == 'height':
        s = ext[2] / mext[2]
    else:
        s = 1.0
    s *= extra_scale
    sv = np.array([s, s, s])
    if mode == 'box' and mext[1] * s < ext[1]:
        sv[1] = ext[1] / mext[1] * extra_scale
    V = (V - (mlo + mhi) / 2) * sv
    c = (lo + hi) / 2
    V[:, 0] += c[0]
    V[:, 1] += c[1]
    V[:, 2] += hi[2] - V[:, 2].max()
    V = V + np.asarray(offset, dtype=np.float64)
    info = dict(mode=mode, scale=[round(float(x), 4) for x in sv], torso=[lo.round(4).tolist(), hi.round(4).tolist()],
                pushed=0, axis_scale=sv)
    if push > 0:
        V, more = push_out(V, F, target_P, target_N, push, push_reach)
        info.update(more)
        info['axis_scale'] = sv * np.array([more['inflate_xy'], more['inflate_xy'], 1.0])
    return V, info


def _inside(V, tree, target_P, target_N, push, reach):
    d, k = tree.query(V)
    n = target_N[k]
    sd = ((V - target_P[k]) * n).sum(1)
    return (d < reach) & (sd < push), sd, n


def _neighbours(F, nv):
    e = np.concatenate([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]])
    e = np.concatenate([e, e[:, ::-1]])
    return e[:, 0], e[:, 1], np.bincount(e[:, 0], minlength=nv)


def push_out(V, F, target_P, target_N, push=0.005, reach=0.12, max_inflate=1.25):
    """Keep the model outside the item's shell (the body is inside it) without crumpling it:
    1. widen the model about the body's vertical axis (x, y only) in 2 % steps until under 10 % of the vertices
       near the shell are more than 1 cm inside it (max x1.25; neck and arm holes keep some inside for good);
    2. the rest: push each inside vertex out along the shell normal, then smooth the push over the mesh
       (neighbour average of the displacement, 8 rounds, re-pushing each round) so neighbours follow and
       triangles do not fold; vertices that moved get normals rebuilt from their faces later."""
    tree = cKDTree(target_P)
    near = tree.query(V)[0] < reach
    c = np.array([target_P[:, 0].mean(), target_P[:, 1].mean()])
    inflate = 1.0
    V0 = V.copy()
    while inflate < max_inflate:
        ins, sd, _ = _inside(V, tree, target_P, target_N, push, reach)
        if (ins & (sd < -0.01)).sum() <= 0.10 * max(near.sum(), 1):
            break
        inflate *= 1.02
        V = V0.copy()
        V[:, :2] = c + (V0[:, :2] - c) * inflate
    base = V.copy()
    a, b, deg = _neighbours(F, len(V))
    disp = np.zeros_like(V)
    moved = np.zeros(len(V), bool)
    for _ in range(8):
        ins, sd, n = _inside(base + disp, tree, target_P, target_N, push, reach)
        disp[ins] += (push - sd[ins])[:, None] * n[ins]
        moved |= ins
        acc = np.zeros_like(V)
        np.add.at(acc, a, disp[b])
        disp = 0.5 * disp + 0.5 * acc / np.maximum(deg, 1)[:, None]
    ins, sd, n = _inside(base + disp, tree, target_P, target_N, push, reach)
    disp[ins] += (push - sd[ins])[:, None] * n[ins]
    moved |= ins | (np.linalg.norm(disp, axis=1) > 1e-4)
    return base + disp, dict(inflate_xy=round(float(inflate), 3), pushed=int(moved.sum()), moved_mask=moved)


def face_normals_welded(V, F, key_V, tol=1e-5):
    """Area-weighted vertex normals of the (deformed) mesh, welded over vertices that share a position in the
    model as loaded (key_V), so UV seams stay smooth."""
    key = np.round(key_V / tol).astype(np.int64)
    _, inv = np.unique(key, axis=0, return_inverse=True)
    inv = inv.reshape(-1)
    acc = np.zeros((inv.max() + 1, 3))
    f = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    for c in range(3):
        np.add.at(acc, inv[F[:, c]], f)
    n = acc[inv]
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)


# ------------------------------------------------------------------ attribute transfer

def _closest_on_tris(p, A, B, C):
    """Closest point barycentrics of p on triangles (A,B,C) (Ericson, real-time collision detection 5.1.5)."""
    ab, ac, ap = B - A, C - A, p - A
    d1, d2 = (ab * ap).sum(-1), (ac * ap).sum(-1)
    bp = p - B
    d3, d4 = (ab * bp).sum(-1), (ac * bp).sum(-1)
    cp = p - C
    d5, d6 = (ab * cp).sum(-1), (ac * cp).sum(-1)
    va = d3 * d6 - d5 * d4
    vb = d5 * d2 - d1 * d6
    vc = d1 * d4 - d3 * d2
    den = np.where(np.abs(va + vb + vc) < 1e-30, 1e-30, va + vb + vc)
    v, w = vb / den, vc / den
    bary = np.stack([1 - v - w, v, w], -1)
    # clamp to the triangle (approximate: project onto the valid simplex)
    bary = np.clip(bary, 0, None)
    bary /= np.maximum(bary.sum(-1, keepdims=True), 1e-12)
    q = bary[..., :1] * A + bary[..., 1:2] * B + bary[..., 2:] * C
    return bary, np.linalg.norm(q - p, axis=-1)


def tri_weights(G, newP, k_near, cand=8):
    """GUESS G6 alternative: barycentric blend of the 8 influences of the 3 corners of the nearest triangle.
    Returns new (joints0_words, weights0, joints1_words, weights1) rows."""
    P = G['pos'].astype(np.float64)
    T = G['tris']
    vt = [[] for _ in range(G['nv'])]
    for ti, t in enumerate(T):
        for v in t:
            vt[v].append(ti)
    tree = cKDTree(P)
    _, kk = tree.query(newP, k=min(cand, len(P)))
    kk = kk.reshape(len(newP), -1)
    jw = np.concatenate([G['joints0_words'], G['joints1_words']], 1)  # nv x 8 words
    ww = np.concatenate([G['weights0'], G['weights1']], 1).astype(np.float64)
    out_j = np.zeros((len(newP), 8), np.uint32)
    out_w = np.zeros((len(newP), 8), np.uint8)
    for i, p in enumerate(newP):
        tl = sorted({t for v in kk[i] for t in vt[v]})
        if not tl:
            src = [(k_near[i], 1.0)]
        else:
            tt = T[tl]
            bary, dist = _closest_on_tris(p[None], P[tt[:, 0]], P[tt[:, 1]], P[tt[:, 2]])
            b = int(np.argmin(dist))
            src = [(tt[b][c], bary[b][c]) for c in range(3)]
        acc = {}
        for v, bw in src:
            for s in range(8):
                if ww[v, s] <= 0:
                    continue
                j = int(jw[v, s] & 0xFFF)
                a = acc.setdefault(j, [0.0, jw[v, s]])
                a[0] += bw * ww[v, s]
        top = sorted(acc.items(), key=lambda kv: -kv[1][0])[:8]
        tot = sum(a[0] for _, a in top) or 1.0
        q = [int(round(255 * a[0] / tot)) for _, a in top]
        q[0] += 255 - sum(q)
        for s, ((j, a), wq) in enumerate(zip(top, q)):
            out_j[i, s] = a[1]
            out_w[i, s] = max(0, min(255, wq))
    return out_j[:, :4], out_w[:, :4], out_j[:, 4:], out_w[:, 4:]


def transfer_rows(G, newP, newN, newUV, uv_mode='model', weights='nearest', flat_uv=None):
    """Rows for every non-position slot of geometry G for the new vertices."""
    P = G['pos'].astype(np.float64)
    tree = cKDTree(P)
    _, k = tree.query(newP)
    nv = G['nv']
    rows = {}
    for s, (fmt, b) in G['raw'].items():
        bpv = D.FMT_SIZE[fmt]
        rows[s] = np.frombuffer(b, 'u1').reshape(nv, bpv)[k].copy()
    # normal (slot 2, octahedral): the model's own normal; bits 20-30 from the nearest vertex (GUESS G9)
    if 2 in G['raw']:
        hi = np.frombuffer(G['raw'][2][1], '<u4')[k]
        rows[2] = D.octa_encode(newN, keep_hi=hi).view('u1').reshape(-1, 4)
    # tangent (slot 11): nearest vertex's tangent made perpendicular to the new normal; sign/A2 bits kept
    if 11 in G['raw']:
        t = G['tangent'][k].astype(np.float64)
        t = t - (t * newN).sum(1, keepdims=True) * newN
        bad = np.linalg.norm(t, axis=1) < 1e-6
        if bad.any():
            alt = np.cross(newN[bad], np.where(np.abs(newN[bad, 2:3]) < 0.9, [[0, 0, 1]], [[1, 0, 0]]))
            t[bad] = alt
        t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-12)
        q = np.clip(np.rint((t + 1) / 2 * 1023), 0, 1023).astype(np.uint32)
        top = np.frombuffer(G['raw'][11][1], '<u4')[k] & np.uint32(0xC0000000)
        rows[11] = (q[:, 0] | (q[:, 1] << 10) | (q[:, 2] << 20) | top).astype('<u4').view('u1').reshape(-1, 4)
    # uv0 (slot 3)
    if 3 in G['raw'] and uv_mode != 'nearest':
        fmt = G['raw'][3][0]
        if uv_mode == 'flat' and flat_uv is not None:
            uv = np.tile(np.asarray(flat_uv, np.float64), (len(newP), 1))
        elif uv_mode == 'model' and newUV is not None:
            uv = newUV
        else:
            uv = None
        if uv is not None:
            if fmt == 0x28:
                rows[3] = np.clip(np.rint(uv * 8192), -32768, 32767).astype('<i2').view('u1').reshape(-1, 4)
            elif fmt == 0x42:
                rows[3] = uv.astype('<f4').view('u1').reshape(-1, 8)
    if weights == 'tri' and all(s in G['raw'] for s in (6, 7, 8, 9)) and G['raw'][8][0] == 0x8C:
        j0, w0, j1, w1 = tri_weights(G, newP, k)
        rows[8] = j0.astype('<u4').view('u1').reshape(-1, 16)
        rows[6] = w0.reshape(-1, 4).copy()
        rows[9] = j1.astype('<u4').view('u1').reshape(-1, 16)
        rows[7] = w1.reshape(-1, 4).copy()
    return {s: r.tobytes() for s, r in rows.items()}, k


# ------------------------------------------------------------------ split + write

def split_by_geometry(dr_geoms, V, F):
    """Each triangle goes to the target geometry with the nearest vertex to its centroid.
    -> {gi: (vertex ids into V, local triangles)}"""
    allP = np.concatenate([G['pos'] for G in dr_geoms]).astype(np.float64)
    owner = np.concatenate([np.full(G['nv'], gi) for gi, G in enumerate(dr_geoms)])
    _, k = cKDTree(allP).query(V[F].mean(1))
    tg = owner[k]
    out = {}
    for gi in range(len(dr_geoms)):
        sel = F[tg == gi]
        if not len(sel):
            continue
        used = np.unique(sel)
        remap = -np.ones(len(V), np.int64)
        remap[used] = np.arange(len(used))
        out[gi] = (used, remap[sel])
    return out


def convert_drawable(dr, V, N, UV, F, opts):
    """Replace every geometry of drawable `dr` with the fitted model (target axes, metres)."""
    geoms = [dr.geometry(gi) for gi in range(len(dr.geos))]
    parts = split_by_geometry(geoms, V, F)
    flat_uv = None
    if opts.get('uv') == 'flat':
        P0 = np.concatenate([G['pos'] for G in geoms])
        U0 = np.concatenate([G['uv0'] for G in geoms])
        c = np.array([0.0, P0[:, 1].min(), (P0[:, 2].min() + P0[:, 2].max()) / 2])  # chest-centre front point
        flat_uv = U0[np.argmin(np.linalg.norm(P0 - c, axis=1))]
    work = []
    info = dict(geoms={})
    for gi, G in enumerate(geoms):
        if gi in parts:
            used, tris = parts[gi]
            pos, nrm, uv = V[used], N[used], (UV[used] if UV is not None else None)
            rows, _ = transfer_rows(G, pos, nrm, uv, opts.get('uv', 'model'), opts.get('weights', 'nearest'), flat_uv)
            kind = 'model'
        elif opts.get('empty', 'degenerate') == 'keep':
            continue
        else:
            # GUESS G8: 3 copies of vertex 0 at the same spot, one zero-area triangle
            keep = np.array([0, 0, 0]) if G['nv'] < 3 else np.array([0, 1, 2])
            pos = np.repeat(G['pos'][:1].astype(np.float64), 3, 0)
            rows = W.rows_of(G, keep)
            tris = np.array([[0, 1, 2]], np.int64)
            kind = 'empty'
        if len(pos) > MAX_NV or len(tris) > MAX_NTRI:
            raise ValueError(f'geometry {gi}: {len(pos)} vertices / {len(tris)} triangles over the limit '
                             f'({MAX_NV}/{MAX_NTRI}); decimate the model first')
        work.append((gi, G, pos, tris, rows, kind))
    h0 = geoms[0]['header']
    if opts.get('keep_quantiser'):
        base, step = np.array(h0['base'], np.float64), np.array(h0['step'], np.float64)
    else:
        allp = [w[2] for w in work] + [G['pos'].astype(np.float64) for gi, G in enumerate(geoms)
                                       if gi not in {w[0] for w in work}]
        base, step = D.fit_quantiser(np.concatenate([D.model_to_slots(p, h0['mode']) for p in allp]))
        base, step = np.asarray(base, np.float64), np.asarray(step, np.float64)
    done = set()
    for gi, G, pos, tris, rows, kind in work:
        slots = D.model_to_slots(pos, G['header']['mode'])
        if opts.get('keep_quantiser'):
            top = base + step * np.array([(1 << 24) - 1, (1 << 24) - 1, (1 << 16) - 1], np.float64)
            slots = np.clip(slots, base, top)
        q = D.encode_positions(slots, base, step)
        blob = W.encode_blob(dr.buf_bytes(dr.geos[gi]['vb']), len(pos), rows, q, base=base, step=step)
        ib, ibinfo = W.build_ib(dr.buf_bytes(dr.geos[gi]['ib']), tris, pos)
        dr.set_geometry(gi, blob, ib, ibinfo, len(pos), pos=pos)
        info['geoms'][gi] = dict(kind=kind, nv=(int(G['nv']), int(len(pos))), ntri=(int(len(G['tris'])), int(len(tris))))
        done.add(gi)
    # geometries not rewritten ('keep') must still decode with a new shared quantiser: re-encode them as they are
    if not opts.get('keep_quantiser'):
        for gi, G in enumerate(geoms):
            if gi in done:
                continue
            pos = G['pos'].astype(np.float64)
            q = D.encode_positions(D.model_to_slots(pos, G['header']['mode']), base, step)
            blob = W.encode_blob(dr.buf_bytes(dr.geos[gi]['vb']), G['nv'], W.rows_of(G), q, base=base, step=step)
            ib, ibinfo = W.serialise_ib(G['meshlets'])
            dr.set_geometry(gi, blob, ib, ibinfo, G['nv'], pos=pos)
            info['geoms'][gi] = dict(kind='kept', nv=(int(G['nv']),) * 2, ntri=(int(len(G['tris'])),) * 2)
    info['quantiser'] = dict(base=base.round(6).tolist(), step=step.tolist())
    return info


def mesh_of(dr):
    """All geometries of a drawable as one mesh (positions float64, triangles re-indexed)."""
    Vs, Fs, off = [], [], 0
    for gi in range(len(dr.geos)):
        G = dr.geometry(gi)
        Vs.append(G['pos'].astype(np.float64))
        Fs.append(G['tris'].astype(np.int64) + off)
        off += G['nv']
    return np.concatenate(Vs), np.concatenate(Fs)


def shell_of(dr):
    P = np.concatenate([dr.geometry(gi)['pos'] for gi in range(len(dr.geos))]).astype(np.float64)
    N = np.concatenate([dr.geometry(gi)['normal'] for gi in range(len(dr.geos))]).astype(np.float64)
    return P, N


def prepare(model, ref_dr, opts):
    """Model (glTF axes) -> fitted vertices/normals in the reference drawable's mesh space."""
    V = to_target_axes(model['V'], opts.get('front', '-y'))
    N = to_target_axes(model['N'], opts.get('front', '-y'))
    s = opts.get('units') or unit_scale(float(V[:, 2].max() - V[:, 2].min()))
    V = V * s
    P, PN = shell_of(ref_dr)
    V0 = V.copy()
    V, info = fit(V, model['F'], P, PN, opts.get('fit', 'box'), opts.get('scale', 1.0), opts.get('offset', (0, 0, 0)),
                  opts.get('push', 0.005))
    moved = info.pop('moved_mask', None)
    sv = info.pop('axis_scale')
    N = N / sv  # normals under a per-axis scale: inverse transpose
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
    if moved is not None and moved.any():
        # normals of pushed vertices from the deformed faces (welded by the model's own positions)
        Nf = face_normals_welded(V, model['F'], V0)
        N = N.copy()
        N[moved] = Nf[moved]
    f = np.cross(V[model['F'][:, 1]] - V[model['F'][:, 0]], V[model['F'][:, 2]] - V[model['F'][:, 0]])
    f0 = np.cross(V0[model['F'][:, 1]] - V0[model['F'][:, 0]], V0[model['F'][:, 2]] - V0[model['F'][:, 0]])
    info['folded_tris'] = int(((f * f0).sum(1) < 0).sum())
    info['flipped_vs_normals'] = int(((f * N[model['F']].sum(1)).sum(1) < 0).sum())
    info['units'] = s
    return V, N, info


def whole_assign(model_V, F, refs):
    """Stretch goal, NOT RUN (only clothing items are decoded on the server): whole-character import.
    refs: {item name: Drawable already in one shared body space}. Every triangle goes to the item with the nearest
    vertex (head, upper body, lower body, feet ...); each item is then converted with convert_drawable on its
    own triangle subset. GUESS: all player items share one mesh space (same root) - check the boxes first."""
    names = list(refs)
    Ps = [shell_of(refs[n])[0] for n in names]
    owner = np.concatenate([np.full(len(P), i) for i, P in enumerate(Ps)])
    _, k = cKDTree(np.concatenate(Ps)).query(model_V[F].mean(1))
    return {names[i]: F[owner[k] == i] for i in range(len(names))}


# ------------------------------------------------------------------ body fit path (--fit body, --uv host, --weights body)

UV_SLOTS = (3, 4, 14, 15)


def _uv_rows(G, slot, face_ids, bary):
    """Barycentric UVs of host geometry G's channel `slot` on faces `face_ids`, encoded in the slot's format."""
    fmt, b = G['raw'][slot]
    nv = G['nv']
    if fmt == 0x28:
        uv = np.frombuffer(b, '<i2').reshape(nv, 2).astype(np.float64) / 8192
    elif fmt == 0x42:
        uv = np.frombuffer(b, '<f4').reshape(nv, 2).astype(np.float64)
    else:
        return None
    T = G['tris'][face_ids]
    u = (bary[:, :, None] * uv[T]).sum(1)
    if fmt == 0x28:
        return np.clip(np.rint(u * 8192), -32768, 32767).astype('<i2').view('u1').reshape(-1, 4)
    return u.astype('<f4').view('u1').reshape(-1, 8)


def _islands(G):
    """UV islands of a host geometry: triangles connected through shared vertex numbers (vertices are split at
    UV seams, so a shared number = same UV)."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    T = G['tris'].astype(np.int64)
    nt = len(T)
    # triangle-vertex incidence -> triangles sharing a vertex
    r = np.repeat(np.arange(nt), 3)
    c = T.ravel()
    A = coo_matrix((np.ones(len(r)), (r, nt + c)), shape=(nt + G['nv'], nt + G['nv']))
    _, lab = connected_components(A, directed=False)
    return lab[:nt]


def _joint_ids(G, slot):
    fmt, b = G['raw'][slot]
    nv = G['nv']
    if fmt == 0x25:
        return np.frombuffer(b, 'u1').reshape(nv, 4).astype(np.int64), None
    if fmt == 0x8C:
        w = np.frombuffer(b, '<u4').reshape(nv, 4)
        return (w & 0x0FFF).astype(np.int64), w
    return None, None


def inpaint_weights(G, carrier, reliable, edges, nv_out, iters=200):
    """Skin weights for the new vertices: rows of reliable vertices are the carrier's; the rest are found by harmonic
    interpolation over the import mesh with the reliable ones fixed (weight inpainting: Abdrashitov, Raichstat,
    Monsar, Hill 2023, 'Robust skin weights transfer via weight inpainting'), then top 4 or 8 influences, quantised to
    a sum of 255, sorted descending. -> {slot: rows} for 6, 7, 8, 9 (only changed rows differ from the carrier)."""
    if not all(s in G['raw'] for s in (6, 8)) or ((7 in G['raw']) != (9 in G['raw'])):
        return {}
    slots = (6, 7) if 7 in G['raw'] else (6,)
    width = 4 * len(slots)
    joints = [_joint_ids(G, s + 2) for s in slots]
    if any(j is None for j, _ in joints):
        return {}
    nv = G['nv']
    weights = [np.frombuffer(G['raw'][s][1], 'u1').reshape(nv, 4) for s in slots]
    J = np.concatenate([j for j, _ in joints], 1)[carrier]
    Wt = np.concatenate(weights, 1)[carrier] / 255.0
    ids = np.unique(J)
    col = np.searchsorted(ids, J)
    X = np.zeros((nv_out, len(ids)))
    np.add.at(X, (np.repeat(np.arange(nv_out), width), col.ravel()), Wt.ravel())
    free = ~reliable
    if free.any() and reliable.any():
        deg = np.bincount(edges.ravel(), minlength=nv_out).astype(np.float64)
        for _ in range(iters):
            acc = np.zeros_like(X)
            np.add.at(acc, edges[:, 0], X[edges[:, 1]])
            np.add.at(acc, edges[:, 1], X[edges[:, 0]])
            avg = acc / np.maximum(deg, 1)[:, None]
            X[free & (deg > 0)] = avg[free & (deg > 0)]
    rows = {s: np.frombuffer(G['raw'][s][1], 'u1').reshape(nv, -1)[carrier].copy() for s in slots + tuple(s + 2 for s in slots)}
    fi = np.where(free)[0]
    if not len(fi):
        return rows
    order = np.argsort(-X[fi], 1)[:, :width]
    top = np.take_along_axis(X[fi], order, 1)
    top = np.where(top < 1e-4, 0, top)
    tot = np.maximum(top.sum(1, keepdims=True), 1e-12)
    q = np.rint(top / tot * 255).astype(np.int64)
    q[:, 0] += 255 - q.sum(1)
    q = np.clip(q, 0, 255)
    jid = ids[order]
    jid = np.where(q > 0, jid, jid[:, :1])
    # A small donor palette may have fewer unique joints than the packed row.
    pad = ((0, 0), (0, width - q.shape[1]))
    q, jid = np.pad(q, pad), np.pad(jid, pad, mode='edge')
    for i, ws in enumerate(slots):
        part = slice(4*i, 4*i+4)
        rows[ws][fi] = q[:, part].astype('u1')
        s, jj, word = ws + 2, jid[:, part], joints[i][1]
        fmt = G['raw'][s][0]
        if fmt == 0x25:
            rows[s][fi] = np.clip(jj, 0, 255).astype('u1')
        else:
            hi = word[carrier[fi]] & np.uint32(0xFFFFF000)
            rows[s][fi] = (hi | jj.astype(np.uint32)).astype('<u4').view('u1').reshape(-1, 16)
    return rows


def convert_drawable_body(dr, V, N, F, opts, bq, wid, fill_mask_fn=None):
    """Replace every geometry of `dr` with the body-fitted model. Every new vertex takes its attributes through the
    BODY: model vertex -> closest body point bq -> closest point on the host surface (any geometry; the triangle
    goes to the geometry most of its corners pick). UVs: barycentric on that host triangle (all channels), one
    host UV island per triangle (corners of another island are duplicated and re-projected into the chosen island),
    so the host's maps (colour, MUV masks, cut-outs) land where the host has them. Other streams: the nearest host
    vertex (normal/tangent rebuilt for the new surface). Skin weights: the carrier's where the host covers that
    body point (host point within opts['reliable'] = 4 cm of it), else inpainted (inpaint_weights).
    fill_mask_fn(gi, G) -> bool mask of host triangles to KEEP next to the import (fill, see tools/convert.py)."""
    from .bodyfit import Surface, welded_edges
    geoms = [dr.geometry(gi) for gi in range(len(dr.geos))]
    surfs = [Surface(G['pos'].astype(np.float64), G['tris'].astype(np.int64)) for G in geoms]
    best = None
    for gi, S in enumerate(surfs):
        q, _, _, fi, ba = S.closest(bq)
        d = np.linalg.norm(q - bq, axis=1)
        if best is None:
            best = [np.zeros(len(bq), np.int64), d, fi, ba]
        else:
            m = d < best[1]
            best[0][m], best[1][m], best[2][m], best[3][m] = gi, d[m], fi[m], ba[m]
    vg = best[0]
    tg = np.array([np.bincount(r, minlength=len(geoms)).argmax() for r in vg[F]])
    reliable_d = opts.get('reliable', 0.04)
    work = []
    info = dict(geoms={})
    for gi, G in enumerate(geoms):
        S = surfs[gi]
        tris_g = F[tg == gi]
        keep_host = fill_mask_fn(gi, G) if fill_mask_fn else np.zeros(len(G['tris']), bool)
        if not len(tris_g) and not keep_host.any():
            if opts.get('empty', 'degenerate') == 'keep':
                continue
            keep = np.array([0, 0, 0]) if G['nv'] < 3 else np.array([0, 1, 2])
            pos = np.repeat(G['pos'][:1].astype(np.float64), 3, 0)
            work.append((gi, G, pos, np.array([[0, 1, 2]], np.int64), W.rows_of(G, keep), 'empty'))
            continue
        used = np.unique(tris_g) if len(tris_g) else np.zeros(0, np.int64)
        q, _, _, fi, ba = S.closest(bq[used]) if len(used) else (None, None, None, np.zeros(0, np.int64), None)
        dist = np.linalg.norm(q - bq[used], axis=1) if len(used) else np.zeros(0)
        # island split
        isl = _islands(G)
        loc = -np.ones(len(V), np.int64)
        loc[used] = np.arange(len(used))
        vid, vfi, vba, vdist = list(used), list(fi), list(ba) if len(used) else [], list(dist)
        out_tris = []
        dup = {}
        isl_surf = {}
        tri_isl = isl[fi[loc[tris_g]]] if len(tris_g) else np.zeros((0, 3), np.int64)
        for t, tri in enumerate(tris_g):
            li = loc[tri]
            ii = tri_isl[t]
            if ii[0] == ii[1] == ii[2]:
                out_tris.append(li)
                continue
            # the island of the corner nearest its host point
            keep_i = ii[np.argmin(dist[li])]
            row = []
            for c in range(3):
                if ii[c] == keep_i:
                    row.append(li[c])
                    continue
                key = (int(tri[c]), int(keep_i))
                if key not in dup:
                    if keep_i not in isl_surf:
                        fl_ = np.where(isl == keep_i)[0]
                        isl_surf[keep_i] = (fl_, Surface(G['pos'].astype(np.float64), G['tris'][fl_].astype(np.int64)))
                    fl, Si = isl_surf[keep_i]
                    qq, _, _, ff, bb = Si.closest(bq[tri[c]][None])
                    dup[key] = len(vid)
                    vid.append(int(tri[c]))
                    vfi.append(int(fl[ff[0]]))
                    vba.append(bb[0])
                    vdist.append(float(np.linalg.norm(qq[0] - bq[tri[c]])))
                row.append(dup[key])
            out_tris.append(np.array(row))
        vid = np.asarray(vid, np.int64)
        vfi = np.asarray(vfi, np.int64)
        vba = np.asarray(vba, np.float64).reshape(-1, 3)
        vdist = np.asarray(vdist, np.float64)
        tris = np.asarray(out_tris, np.int64).reshape(-1, 3)
        n_imp = len(vid)
        # carrier vertex = the host corner with the largest barycentric weight
        carrier = G['tris'][vfi, np.argmax(vba, 1)].astype(np.int64) if n_imp else np.zeros(0, np.int64)
        nvh = G['nv']
        rows = {}
        for s, (fmt, b) in G['raw'].items():
            bpv = D.FMT_SIZE[fmt]
            rows[s] = np.frombuffer(b, 'u1').reshape(nvh, bpv)[carrier].copy()
        newN = N[vid]
        if 2 in G['raw']:
            hi = np.frombuffer(G['raw'][2][1], '<u4')[carrier]
            rows[2] = D.octa_encode(newN, keep_hi=hi).view('u1').reshape(-1, 4)
        if 11 in G['raw'] and n_imp:
            t = G['tangent'][carrier].astype(np.float64)
            t = t - (t * newN).sum(1, keepdims=True) * newN
            bad = np.linalg.norm(t, axis=1) < 1e-6
            if bad.any():
                t[bad] = np.cross(newN[bad], np.where(np.abs(newN[bad, 2:3]) < 0.9, [[0, 0, 1]], [[1, 0, 0]]))
            t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-12)
            qt = np.clip(np.rint((t + 1) / 2 * 1023), 0, 1023).astype(np.uint32)
            top = np.frombuffer(G['raw'][11][1], '<u4')[carrier] & np.uint32(0xC0000000)
            rows[11] = (qt[:, 0] | (qt[:, 1] << 10) | (qt[:, 2] << 20) | top).astype('<u4').view('u1').reshape(-1, 4)
        if opts.get('uv', 'host') == 'host' and n_imp:
            for s in UV_SLOTS:
                if s in G['raw']:
                    r = _uv_rows(G, s, vfi, vba)
                    if r is not None:
                        rows[s] = r
        reliable = vdist < reliable_d
        wr = {}
        if opts.get('weights', 'body') == 'body' and n_imp:
            # edges of the import triangles in this geometry, duplicates welded to their originals by position
            wloc = wid[vid]
            _, wl = np.unique(wloc, return_inverse=True)
            e = welded_edges(tris, wl)
            nwl = wl.max() + 1
            # inpaint on welded ids, then scatter
            relw = np.zeros(nwl, bool)
            np.logical_or.at(relw, wl, reliable)
            first = np.zeros(nwl, np.int64)
            first[wl[::-1]] = np.arange(len(wl))[::-1]
            wr = inpaint_weights(G, carrier[first], relw, e, nwl)
            for s, r in wr.items():
                rows[s] = r[wl]
        # fill: host triangles kept as they are
        pos = V[vid]
        if keep_host.any():
            ht = G['tris'][keep_host].astype(np.int64)
            hv = np.unique(ht)
            remap = -np.ones(nvh, np.int64)
            remap[hv] = n_imp + np.arange(len(hv))
            for s, (fmt, b) in G['raw'].items():
                bpv = D.FMT_SIZE[fmt]
                rows[s] = np.concatenate([rows[s].reshape(n_imp, bpv) if n_imp else np.zeros((0, bpv), 'u1'),
                                          np.frombuffer(b, 'u1').reshape(nvh, bpv)[hv]])
            pos = np.concatenate([pos, G['pos'][hv].astype(np.float64)])
            tris = np.concatenate([tris, remap[ht]])
        if len(pos) > MAX_NV or len(tris) > MAX_NTRI:
            raise ValueError(f'geometry {gi}: {len(pos)} vertices / {len(tris)} triangles over the limit')
        rows = {s: np.ascontiguousarray(r).tobytes() for s, r in rows.items()}
        info['geoms'][gi] = dict(kind='model', import_v=int(n_imp), dup_v=int(n_imp - len(used)),
                                 fill_v=int(len(pos) - n_imp), fill_t=int(keep_host.sum()),
                                 weights_inpainted=int((~relw[wl]).sum()) if wr and len(e) and relw.any() else 0, host_dist_med=round(float(np.median(vdist)), 4)
                                 if n_imp else None)
        work.append((gi, G, pos, tris, rows, 'model'))
    h0 = geoms[0]['header']
    base, step = D.fit_quantiser(np.concatenate([D.model_to_slots(w[2], h0['mode']) for w in work]))
    base, step = np.asarray(base, np.float64), np.asarray(step, np.float64)
    for gi, G, pos, tris, rows, kind in work:
        slots = D.model_to_slots(pos, G['header']['mode'])
        qq = D.encode_positions(slots, base, step)
        blob = W.encode_blob(dr.buf_bytes(dr.geos[gi]['vb']), len(pos), rows, qq, base=base, step=step)
        ib, ibinfo = W.build_ib(dr.buf_bytes(dr.geos[gi]['ib']), tris, pos)
        dr.set_geometry(gi, blob, ib, ibinfo, len(pos), pos=pos)
        gi_info = info['geoms'].setdefault(gi, dict(kind=kind))
        gi_info.update(nv=(int(G['nv']), int(len(pos))), ntri=(int(len(G['tris'])), int(len(tris))))
    info['quantiser'] = dict(base=base.round(6).tolist(), step=step.tolist())
    return info


def prepare_body(model, ref_dr, body, opts):
    """Model (glTF axes) -> vertices/normals fitted to the wearer's BODY (bodyfit.fit_body); the host shell only
    gives the hem height (flat layouts) and the landmark box (worn models)."""
    from . import bodyfit as B
    V = to_target_axes(model['V'], opts.get('front', '-y'))
    N = to_target_axes(model['N'], opts.get('front', '-y'))
    s = opts.get('units') or unit_scale(float(V[:, 2].max() - V[:, 2].min()))
    V = V * s
    P, PN = shell_of(ref_dr)

    def box_fit(Vm):
        Vf, info = fit(Vm, model['F'], P, PN, 'box', opts.get('scale', 1.0), opts.get('offset', (0, 0, 0)), push=0)
        info.pop('moved_mask', None)
        info.pop('axis_scale', None)
        return Vf, info
    Vf, Nf, info, V0 = B.fit_body(V, N, model['F'], body, P, PN, layout=opts.get('layout', 'auto'),
                                  clear=opts.get('clear', 0.008), box_fit=box_fit)
    info['units'] = s
    return Vf, Nf, info, V0
