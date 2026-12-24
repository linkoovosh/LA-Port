"""Tiny software rasteriser for fit previews (no GPU, no matplotlib): orthographic views of meshes in item mesh space
(Z up, front = -y), z-buffered, Lambert-shaded, per-mesh or per-vertex colours, written as PNG with zlib only.

views: front (camera at -y looking +y), back (+y looking -y), side (+x looking -x), left (-x looking +x).
"""
import struct
import zlib

import numpy as np

VIEWS = {  # (screen-x axis, screen-x sign, depth axis, depth sign: larger = nearer the camera)
    'front': (0, 1, 1, -1),
    'back': (0, -1, 1, 1),
    'side': (1, -1, 0, 1),   # camera at +x: screen right = -y (the front)
    'left': (1, 1, 0, -1),
}


def write_png(path, img):
    """img: HxWx3 uint8."""
    h, w, _ = img.shape
    raw = b''.join(b'\x00' + img[y].tobytes() for y in range(h))

    def chunk(t, d):
        c = struct.pack('>I', len(d)) + t + d
        return c + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b'')
    open(path, 'wb').write(png)


def render(meshes, view='front', px_per_m=600, box=None, bg=(235, 235, 240), light=(0.3, -0.8, 0.5)):
    """meshes: list of dict(V=(n,3), F=(m,3), colour=(r,g,b) or vcol=(n,3) uint8, alpha_skip=bool).
    box: ((xmin,zmin),(xmax,zmax)) in screen metres, else from all meshes. Returns HxWx3 uint8."""
    sx, ss, dz, ds = VIEWS[view]
    allp = np.concatenate([m['V'] for m in meshes])
    if box is None:
        u = allp[:, sx] * ss
        lo = np.array([u.min(), allp[:, 2].min()]) - 0.03
        hi = np.array([u.max(), allp[:, 2].max()]) + 0.03
    else:
        lo, hi = np.array(box[0], float), np.array(box[1], float)
    W = int((hi[0] - lo[0]) * px_per_m) + 1
    H = int((hi[1] - lo[1]) * px_per_m) + 1
    img = np.empty((H, W, 3), np.float32)
    img[:] = bg
    zb = np.full((H, W), -np.inf, np.float32)
    L = np.asarray(light, float)
    L /= np.linalg.norm(L)
    for m in meshes:
        V = np.asarray(m['V'], float)
        F = np.asarray(m['F'], np.int64)
        X = (V[:, sx] * ss - lo[0]) * px_per_m
        Y = (hi[1] - V[:, 2]) * px_per_m
        Z = V[:, dz] * ds
        a, b, c = V[F[:, 0]], V[F[:, 1]], V[F[:, 2]]
        n = np.cross(b - a, c - a)
        n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
        shade = 0.35 + 0.65 * np.abs(n @ L)   # two-sided
        vcol = m.get('vcol')
        col = np.asarray(m.get('colour', (180, 180, 180)), np.float32)
        for t in range(len(F)):
            i, j, k = F[t]
            x0, x1, x2 = X[i], X[j], X[k]
            y0, y1, y2 = Y[i], Y[j], Y[k]
            xa, xb = int(max(min(x0, x1, x2), 0)), int(min(max(x0, x1, x2), W - 1)) + 1
            ya, yb = int(max(min(y0, y1, y2), 0)), int(min(max(y0, y1, y2), H - 1)) + 1
            if xa >= xb or ya >= yb:
                continue
            den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
            if abs(den) < 1e-12:
                continue
            gx, gy = np.meshgrid(np.arange(xa, xb) + 0.5, np.arange(ya, yb) + 0.5)
            w0 = ((y1 - y2) * (gx - x2) + (x2 - x1) * (gy - y2)) / den
            w1 = ((y2 - y0) * (gx - x2) + (x0 - x2) * (gy - y2)) / den
            w2 = 1 - w0 - w1
            ins = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
            if not ins.any():
                continue
            z = w0 * Z[i] + w1 * Z[j] + w2 * Z[k]
            sub = zb[ya:yb, xa:xb]
            win = ins & (z > sub)
            if not win.any():
                continue
            sub[win] = z[win]
            if vcol is not None:
                cc = (w0[..., None] * vcol[i] + w1[..., None] * vcol[j] + w2[..., None] * vcol[k])
                img[ya:yb, xa:xb][win] = cc[win] * shade[t]
            else:
                img[ya:yb, xa:xb][win] = col * shade[t]
    return np.clip(img, 0, 255).astype(np.uint8)


def sheet(images, gap=6, bg=(255, 255, 255)):
    h = max(i.shape[0] for i in images)
    w = sum(i.shape[1] for i in images) + gap * (len(images) - 1)
    out = np.empty((h, w, 3), np.uint8)
    out[:] = bg
    x = 0
    for i in images:
        out[:i.shape[0], x:x + i.shape[1]] = i
        x += i.shape[1] + gap
    return out
