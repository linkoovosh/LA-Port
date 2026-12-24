"""Private --clean-vest conversion path. Preserve the folded garment's local
detail and keep weights independent of UV splits. See HANDOVER-astra-import."""
import numpy as np
from scipy.sparse import coo_matrix, eye
from scipy.sparse.linalg import splu
from scipy.spatial import cKDTree

from . import bodyfit as B, drawable as D, writer as W


def _solver(X, edges, radius):
    # Screened Poisson smoothing on *displacements*, not coordinates. Small
    # buckle edges need much stronger coupling than broad fabric triangles.
    i, j = edges.T
    w = radius**2 / np.maximum(np.sum((X[i] - X[j])**2, axis=1), 1.e-8)
    L = coo_matrix((np.r_[w, w, -w, -w], (np.r_[i, j, i, j], np.r_[i, j, j, i])),
                   shape=(len(X), len(X)))
    return splu((eye(len(X)) + L).tocsc()).solve


def fair(V0, V, F, wid, body):
    """Weld UV splits, fit a smooth displacement to the body targets and
    enforce clearance on the surface. Final exact crossings are checked on disk."""
    n = wid.max() + 1
    X = B.to_welded(V0, wid, n)
    edges = B.welded_edges(F, wid)
    solve = _solver(X, edges, .038)
    Y = X + solve(B.to_welded(V - V0, wid, n))
    faces = wid[F]
    # Long edges and triangle interiors can cut through the body even with all
    # three corners clear. Move their endpoints together along the skin normal.
    I = np.arange(n)[:, None]
    samples = [I, edges[np.linalg.norm(X[edges[:, 0]] - X[edges[:, 1]], axis=1) > .014], faces]
    # Repeat an endpoint to sample at 1/4 and 3/4 on the deformed long edges.
    relax = _solver(X, edges, .012)
    for iteration in range(16):
        pos, neg = np.zeros_like(Y), np.zeros_like(Y)
        long = edges[np.linalg.norm(Y[edges[:,0]] - Y[edges[:,1]], axis=1) > .035]
        for ids in samples + [long[:, [0,0,0,1]], long[:, [0,1,1,1]]]:
            P = Y[ids].mean(1)
            q, normal, sd, _, _ = body.all.closest(P)
            bad = sd < .003
            if bad.any():
                d = (.0045 - sd[bad])[:, None] * normal[bad]
                for idx in ids[bad].T:
                    np.maximum.at(pos, idx, d)
                    np.minimum.at(neg, idx, d)
        move = pos + neg
        if not move.any():
            break
        Y += relax(move) * 1.15
    lens = lambda p: np.linalg.norm(p[edges[:, 0]] - p[edges[:, 1]], axis=1)
    return Y[wid], dict(max_stretch=float((lens(Y) / np.maximum(lens(X), 1e-7)).max()),
                        min_gap=float(body.all.closest(Y)[2].min()))


def unit(X):
    return X / np.maximum(np.linalg.norm(X, axis=1, keepdims=True), 1e-15)


def frames(P, F, uv, normal_groups=None):
    """Angle weighted normals, respecting source splits. Split off rare
    folded corners instead of reversing the triangle or reversing its neighbours."""
    p = P[F]
    e = p[:, 1:] - p[:, :1]
    fn = unit(np.cross(e[:, 0], e[:, 1]))
    N = np.zeros_like(P)
    for i in range(3):
        a = unit(p[:, (i + 1) % 3] - p[:, i])
        b = unit(p[:, i - 1] - p[:, i])
        angle = np.arccos(np.clip((a * b).sum(1), -1, 1))
        np.add.at(N, F[:, i], fn * angle[:, None])
    if normal_groups is not None:
        # UV splits introduced by painted triangles retain their original normals.
        _,groups=np.unique(normal_groups,return_inverse=True)
        merged=np.zeros_like(N)
        np.add.at(merged,groups.ravel(),N)
        N=merged[groups.ravel()]
    N = unit(N)
    bad = (fn * N[F].sum(1)).sum(1) < .1
    ids = np.r_[np.arange(len(P)), F[bad].ravel()]
    N = np.vstack([N, np.repeat(fn[bad], 3, axis=0)])
    N[np.linalg.norm(N, axis=1) < .5] = [0, 0, 1]
    tri = F.copy()
    tri[bad] = np.arange(len(P), len(ids)).reshape(-1, 3)
    # Tangent and handedness from the actual mapped primary UVs.
    d = uv[F[:, 1:]] - uv[F[:, :1]]
    s = np.sign(np.linalg.det(d))[:, None]
    U = unit(s * (e[:, 0] * d[:, 1, 1:] - e[:, 1] * d[:, 0, 1:]))
    V = unit(s * (e[:, 1] * d[:, 0, :1] - e[:, 0] * d[:, 1, :1]))
    T, Bn = np.zeros_like(N), np.zeros_like(N)
    for i in range(3):
        np.add.at(T, tri[:, i], U)
        np.add.at(Bn, tri[:, i], V)
    T -= N * (T * N).sum(1, keepdims=True)
    zero = np.linalg.norm(T, axis=1) < 1.e-7
    T[zero] = np.cross(N[zero], np.eye(3)[np.argmin(abs(N[zero]), axis=1)])
    T = unit(T)
    hand = (np.cross(N, T) * Bn).sum(1)
    return ids, tri, N, D.tangent_encode(T, hand)


def transfer(G, V, F, wid, palette):
    """Interpolate a smooth field in garment space, once per welded point.
    All points, including disconnected buckles, have a local donor anchor.
    GUESS: 30 mm neighbourhood for the normal vest skin; never use extended
    cloth binding words with a different simulation mesh."""
    slots = (6, 7) if 7 in G['raw'] else (6,)
    if not 0 < palette <= 256 or any(G['raw'][s+2][0] != 0x25 for s in slots):
        raise ValueError('clean vest requires a byte-joint host with its own palette')
    def read(s):
        return np.frombuffer(G['raw'][s][1], 'u1').reshape(-1, 4)
    j = np.hstack([read(s+2) for s in slots])
    w = np.hstack([read(s) for s in slots]).astype(float)
    if j[w > 0].max() >= palette or (w.sum(1) == 0).any():
        raise ValueError('invalid host skin')
    donor = np.zeros((G['nv'], palette))
    np.add.at(donor, (np.arange(G['nv'])[:, None], np.where(w > 0, j, 0)), w)
    donor /= donor.sum(1, keepdims=True)
    X = B.to_welded(V, wid, wid.max() + 1)
    dist, near = cKDTree(G['pos']).query(X, k=min(G['nv'], 48))
    # Taper to zero at the last neighbour to avoid a jump when neighbours exchange.
    d2 = dist**2 - dist[:, :1]**2
    a = np.exp(-d2 / (2 * .030**2)) * np.maximum(0, 1 - d2 / np.maximum(1e-12, d2[:, -1:]))
    a /= a.sum(1, keepdims=True)
    anchors = np.einsum('ij,ijk->ik', a, donor[near])
    smooth = _solver(X, B.welded_edges(F, wid), .015)(anchors)
    # Largest remainder quantisation for both 4 and 8 influence LODs.
    k = 4 * len(slots)
    ids = np.argsort(-smooth, axis=1, kind='stable')[:, :k]
    top = np.take_along_axis(smooth, ids, 1).clip(min=0)
    weights = top * (255 / top.sum(1, keepdims=True))
    q = np.floor(weights).astype(int)
    order = np.argsort(q - weights, axis=1)
    rank = np.argsort(order, axis=1)
    q += (rank < 255 - q.sum(1, keepdims=True))
    order = np.argsort(-q, axis=1, kind='stable')
    ids, q = (np.take_along_axis(x, order, 1) for x in (ids, q))
    ids = np.where(q > 0, ids, ids[:, :1])
    if ids.shape[1] < k:
        pad = ((0, 0), (0, k - ids.shape[1]))
        ids, q = np.pad(ids, pad, mode='edge'), np.pad(q, pad)
    assert np.all(q.sum(1) == 255) and ids.max() < palette
    rows = {}
    for i, slot in enumerate(slots):
        for s, x in ((slot, q), (slot+2, ids)):
            rows[s] = x[wid, i*4:i*4+4].astype('u1')
    return rows


def swatch(G, uv):
    """GUESS: a single patch inside a large fabric triangle avoids crossing
    unrelated UV islands, cutout masks and reflective bands. Channel 2 can
    contain extreme float values, so take an actual sample, not a blend."""
    T = G['tris']
    P = G['pos'][T]
    e = P[:, 1:] - P[:, :1]
    area = np.linalg.norm(np.cross(e[:, 0], e[:, 1]), axis=1)
    uv_tri = G['uv0'][T]
    det = np.abs(np.linalg.det(uv_tri[:, 1:] - uv_tri[:, :1]))
    center = P.mean(1)
    # Prefer the back panel, away from the zip, piping and neck.
    score = area * det * ((center[:, 1] > .05) & (center[:, 2] > .08) &
                          (center[:, 2] < .35) & (np.abs(center[:, 0]) < .14))
    tri = T[np.argmax(score if score.max() > 0 else area * det)]
    fixed = tri[0]
    # Pack the model's UV square strictly inside the selected triangle.
    if uv is None or not np.isfinite(uv).all():
        raise ValueError('clean vest needs finite model UVs')
    t = (uv - uv.min(0)) / np.maximum(np.ptp(uv, axis=0), 1e-9)
    b = .16 + .30 * t
    st = G['uv0'][tri]
    mapped = st[0] + b @ (st[1:] - st[0])
    return fixed, mapped


def convert(dr, V, F, wid, uv, ref, fill_fn):
    """Private gilethivis non-cloth layout: each base has TWO independent
    whole-vest LODs with different palette sizes. +hi and +lo have one each.
    Do not divide one jacket between the two base LODs."""
    if len(dr.geos) != (1 if '+' in dr.name else 2):
        raise ValueError('unrecognised gilet LOD layout')
    sample, mapped = swatch(ref, uv)
    ids, tri, normals, tan = frames(V, F, mapped)
    info = dict(geoms={}, swatch=ref['uv0'][sample].tolist())
    jobs = []
    for gi, geo in enumerate(dr.geos):
        G = dr.geometry(gi)
        palette = W.u16(dr.r.sys, geo['record'] + 0x24)
        if G['header']['mode'] != 1 or np.any(np.ptp(G['pos'], axis=0) < [.25, .15, .34]):
            raise ValueError('incomplete vest geometry')
        skin = transfer(G, V, F, wid, palette)
        keep = fill_fn(gi, G)
        ht = G['tris'][keep]
        hv, remap = np.unique(ht, return_inverse=True)
        pos = np.vstack([V[ids], G['pos'][hv]])
        tris = np.vstack([tri, len(ids) + remap.reshape(-1, 3)])
        if max(len(pos), len(tris)) > 65535:
            raise ValueError('LOD exceeds u16 budget')
        rows = {}
        # Use one material sample across LODs; keep fill attributes unchanged.
        for s, (fmt, data) in G['raw'].items():
            orig = np.frombuffer(data, 'u1').reshape(G['nv'], -1)
            if s in skin:
                part = skin[s][ids]
            elif s == 17:
                # GUESS: opaque auxiliary data, variable width by LOD. Never
                # interpolate its packed bits or inherit a different LOD's row.
                part = orig[cKDTree(G['pos']).query(V)[1][ids]]
            elif s == 2:
                high = np.frombuffer(ref['raw'][2][1], '<u4')[sample]
                part = D.octa_encode(normals, high)
            elif s in (11, 19):
                part = tan
            elif s == 3 and fmt == 0x28:
                part = np.rint(mapped[ids] * 8192).clip(-32768, 32767).astype('<i2')
            else:
                if ref['raw'][s][0] != fmt:
                    raise ValueError(f'unexpected material format {s}/{fmt}')
                part = np.repeat(np.frombuffer(ref['raw'][s][1], 'u1').reshape(ref['nv'], -1)[sample:sample+1],
                                 len(ids), axis=0)
            rows[s] = part.tobytes() + orig[hv].tobytes()
        jobs.append((geo, G, pos, tris, rows))
        info['geoms'][gi] = dict(kind='model', nv=[G['nv'], len(pos)], ntri=[len(G['tris']), len(tris)],
                                 import_v=len(ids), fill_v=len(hv), fill_t=len(ht), palette=palette,
                                 weights_smoothed=int(wid.max()+1), influences=8 if 7 in skin else 4)
    base, step = D.fit_quantiser(D.model_to_slots(np.vstack([job[2] for job in jobs]), 1))
    for gi, (geo, G, pos, tris, rows) in enumerate(jobs):
        q = D.encode_positions(D.model_to_slots(pos, 1), base, step)
        vb = W.encode_blob(dr.buf_bytes(geo['vb']), len(pos), rows, q, base, step)
        ib, meta = W.build_ib(dr.buf_bytes(geo['ib']), tris, pos)
        dr.set_geometry(gi, vb, ib, meta, len(pos), pos=pos)
    return info


def rename(data, virtual, src, dst):
    """Keep the one embedded base joaat consistent in each companion file."""
    def key(name):
        h = 0
        for c in name.split('+')[0].lower().encode():
            h = ((h+c) * 1025) & 0xffffffff
            h ^= h >> 6
        h = h * 9 & 0xffffffff
        return (((h ^ (h >> 11)) * 32769) & 0xffffffff).to_bytes(4, 'little')
    old, new = key(src), key(dst)
    if data[:virtual].count(old) != 1:
        raise ValueError(f'{src}: embedded name mismatch')
    return data[:virtual].replace(old, new) + data[virtual:]
