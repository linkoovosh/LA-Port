"""Audit final RSC8 kits from --clean-vest including renamed add-ons.
Usage: python -I tools/check_cleanvest.py work/out-shop kit/stream-convshop4 ...
Uses converted manifests to distinguish fill triangles and imported faces.
"""
import hashlib
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import numpy as np
from gta6imp import writer as W, drawable as D, cleanvest


def check_meshlets(g):
    m = g['meshlets']
    base = start = 0
    for i, (a, b, c, _, _) in enumerate(m['desc']):
        assert b == base and c == start
        nv, nt = (a & 127)+1, ((a >> 7) & 127)+1
        words = m['tris'][start:start+nt]
        assert len(words) == nt and np.all(words >> 21 == i)
        for j in (0, 7, 14):
            assert np.all((words >> j & 127) < nv)
        base += nv
        start += nt
    assert (base, start) == (m['nremap'], m['ntri'])
    assert m['remap'].max() < g['nv']
    return m['n']


def check_geo(dr, i, report, nfaces):
    g = dr.geometry(i)
    n = report['import_v']
    T = g['tris']
    assert np.all((T < n).all(1) | (T >= n).all(1))
    T = T[(T < n).all(1)]
    assert len(T) == nfaces
    slots = [s for s in (6, 7) if s in g['raw']]
    def packed(s):
        return np.frombuffer(g['raw'][s][1], 'u1').reshape(g['nv'], 4)[:n]
    q = np.hstack([packed(s) for s in slots])
    j = np.hstack([packed(s + 2) for s in slots])
    assert np.all(q.sum(1) == 255) and np.all(q[:, 1:] <= q[:, :-1])
    assert j.max() < W.u16(dr.r.sys, dr.geos[i]['record'] + 0x24)
    # Equal packed positions must have identical skinning, even at split seams.
    _, idx = np.unique(g['pos_fields'][:n], axis=0, return_inverse=True)
    idx = idx.ravel()
    rep = np.zeros(idx.max()+1, int)
    rep[idx] = np.arange(n)
    assert np.array_equal(q, q[rep[idx]]) and np.array_equal(j, j[rep[idx]])
    assert W.count_flipped(dict(g, tris=T)) == 0
    for slot in (11, 19):
        if slot in g['raw']:
            t = D.tangent_decode_raw(np.frombuffer(g['raw'][slot][1], '<u4')[:n])[0]
            assert np.abs((t * g['normal'][:n]).sum(1)).max() < .01
    assert all(np.isfinite(g[k]).all() for k in ('pos', 'normal', 'uv0', 'uv1', 'uv2', 'uv3') if k in g)
    # Re-encode from model space to bound floating-point decoding loss.
    h = g['header']
    qpos = D.encode_positions(D.model_to_slots(g['pos'].astype(float), h['mode']),
                              h['base'], h['step'])
    again, _ = D.decode_positions(bytes(0x80) + qpos.tobytes(), h)
    delta = np.abs(again - D.model_to_slots(g['pos'], h['mode']))
    assert np.all(delta <= np.abs(h['step']) + 2 * np.spacing(abs(again)))
    return n - len(rep), check_meshlets(g)


def main(root, kits):
    man = {}
    for path in root.glob('*/manifest.json'):
        meta = json.loads(path.read_text())
        if meta.get('_opts', {}).get('clean_vest'):
            for name, row in meta.items():
                if not name.startswith('_'):
                    man[name] = (row, meta['_model']['ntri'])
    for folder in kits:
        files = json.loads((folder/'manifest.txt').read_text())
        assert set(files) == {p.stem for p in folder.glob('*.zdd')} and files
        seams = meshes = geos = 0
        for name, row in files.items():
            data = (folder/(name+'.zdd')).read_bytes()
            assert hashlib.sha256(data).hexdigest() == row['sha256'] and len(data) == row['bytes']
            v, p = (W.u32(data, i) & 0x7ffffff0 for i in (8, 12))
            assert data[:16] == W.rsc8_header(v, p) and 16+v+p == len(data)
            src = Path(row['src']).stem if 'src' in row else name
            rec, nfaces = man[src]
            if 'src' in row:
                data = data[:16] + cleanvest.rename(data[16:], v, name, src)
            assert hashlib.sha256(data).hexdigest() == rec['sha256']
            assert not rec['inside_2mm_written'] and not rec['info']['crossing_faces']
            dr = W.Drawable(data[16:], v, name)
            assert len(dr.geos) == (1 if '+' in name else 2)
            for i in range(len(dr.geos)):
                try:
                    ns, nm = check_geo(dr, i, rec['info']['geoms'][str(i)], nfaces)
                except Exception as err:
                    raise RuntimeError(f'{name} geometry {i}') from err
                seams += ns
                meshes += nm
                geos += 1
        print(f'{folder} files={len(files)} lods={geos} seam_copies={seams} meshlets={meshes} bad=0')


if __name__ == '__main__':
    if len(sys.argv) < 3 or not __debug__:
        raise SystemExit('Run without -O and pass output root and at least one kit folder')
    main(Path(sys.argv[1]), list(map(Path, sys.argv[2:])))
