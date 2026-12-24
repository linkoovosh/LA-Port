"""Cut see-through parts out of the mesh, because the game's character surface has no alpha.

Hair cards, lashes, lace and torn hems are pictures on flat strips. Kept whole they would show as solid boards; a model
with them used to be refused. Here the strips are cut along the picture's edge, so what was visible stays and the rest
goes. Glass and other sheets that are mostly see-through are left out whole.
"""
import numpy as np

STEPS = (1, 2, 3, 4, 6, 8, 12, 16)


def alpha_map(image, factor, cutoff):
    """The picture's alpha as a field that is positive where something shows; None when all of it shows."""
    if image is None:
        return None if factor >= cutoff else np.full((1, 1), -1., 'f')
    if image.mode not in ('RGBA', 'LA', 'PA') and 'transparency' not in image.info:
        return None if factor >= cutoff else np.full((1, 1), -1., 'f')
    a = np.asarray(image.convert('RGBA').getchannel('A'), 'f') * (factor / 255.)
    return None if a.min() >= cutoff else a - cutoff


def sample(field, uv, wrap):
    """Bilinear, at glTF texture coordinates."""
    h, w = field.shape
    out = []
    for c, n, mode in ((0, w, wrap[0]), (1, h, wrap[1])):
        x = uv[:, c] * n - .5
        i = np.floor(x).astype(np.int64)
        f = (x - i).astype('f')
        pair = []
        for k in (i, i + 1):
            if mode == 33071:
                k = np.clip(k, 0, n - 1)
            elif mode == 33648:
                k = np.abs((k % (2 * n) + 2 * n) % (2 * n))
                k = np.where(k < n, k, 2 * n - 1 - k)
            else:
                k = k % n
            pair.append(k)
        out.append((pair, f))
    (x, fx), (y, fy) = out
    return ((field[y[0], x[0]] * (1 - fx) + field[y[0], x[1]] * fx) * (1 - fy) +
            (field[y[1], x[0]] * (1 - fx) + field[y[1], x[1]] * fx) * fy)


def shrink(field, step):
    """Average over about a grid cell, so a cell sees what lies in it and not one lucky texel."""
    while step >= 2 and min(field.shape) >= 2:
        h, w = (n // 2 * 2 for n in field.shape)
        f = field[:h, :w]
        field = (f[::2, ::2] + f[1::2, ::2] + f[::2, 1::2] + f[1::2, 1::2]) / 4
        step /= 2
    return field


def grid(n):
    """The corners of an n-fold split triangle and its small triangles."""
    row = [[(i, k) for k in range(n + 1 - i)] for i in range(n + 1)]
    number = {p: q for q, p in enumerate(p for r in row for p in r)}
    bary = np.array([((n - i - k) / n, i / n, k / n) for (i, k) in number])
    tri = []
    for i in range(n):
        for k in range(n - i):
            tri.append((number[i, k], number[i + 1, k], number[i, k + 1]))
            if k + 1 < n - i:
                tri.append((number[i + 1, k], number[i + 1, k + 1], number[i, k + 1]))
    return bary, np.array(tri)


def cut(tri, uv, field, wrap, room):
    """(source corners, their shares, new triangles): every new point is a mix of three old ones.

    `room` limits the triangles added; the grid gets coarser until it fits."""
    size = np.array(field.shape[::-1], float)
    t = uv[tri]
    texel = t * size
    longest = np.sqrt(np.max(np.sum((texel[:, [1, 2, 0]] - texel) ** 2, axis=2), axis=1))
    # Look closely first: does a triangle show anything, and does it hide anything?
    probe, _ = grid(12)
    low, high = np.full(len(tri), np.inf), np.full(len(tri), -np.inf)
    for start in range(0, len(tri), 4096):
        part = t[start:start + 4096]
        q = np.einsum('pc,fcx->fpx', probe, part)
        v = sample(field, q.reshape(-1, 2), wrap).reshape(len(part), -1)
        low[start:start + 4096], high[start:start + 4096] = v.min(1), v.max(1)
    whole = low >= 0
    mixed = ~whole & (high >= 0)
    pieces = [(tri[whole].reshape(-1, 1).repeat(3, 1), np.tile([1., 0., 0.], (int(whole.sum()) * 3, 1)))]
    todo = np.flatnonzero(mixed)
    if len(todo):
        fine = 5.
        while True:
            n = np.ceil(longest[todo] / fine).clip(1, STEPS[-1])
            n = np.array([next(s for s in STEPS if s >= k) for k in n])
            if (n ** 2).sum() * .75 <= room or fine > 4096:
                break
            fine *= 1.4
        for s in np.unique(n):
            ids = todo[n == s]
            bary, small = grid(int(s))
            part = t[ids]
            q = np.einsum('pc,fcx->fpx', bary, part)
            soft = shrink(field, float(np.median(longest[ids])) / s / 2)
            v = sample(soft, q.reshape(-1, 2), wrap).reshape(len(ids), -1)
            v = np.where(abs(v) < 1e-6, 1e-6, v)
            val = v[:, small].reshape(-1, 3)                       # small triangles: alpha at their corners
            wgt = np.broadcast_to(bary[small], (len(ids),) + bary[small].shape).reshape(-1, 3, 3)
            own = np.repeat(ids, len(small))
            inside = val > 0
            count = inside.sum(1)
            full = count == 3
            out = [(own[full], wgt[full])]
            for number in (1, 2):
                rows = np.flatnonzero(count == number)
                if not len(rows):
                    continue
                # Turn the odd corner to the front, then cut its two edges where alpha crosses the limit.
                odd = np.argmax(inside[rows] if number == 1 else ~inside[rows], axis=1)
                turn = (odd[:, None] + np.arange(3)) % 3
                a = np.take_along_axis(val[rows], turn, 1)
                w = np.take_along_axis(wgt[rows], turn[:, :, None], 1)
                f1 = (a[:, 0] / (a[:, 0] - a[:, 1]))[:, None]
                f2 = (a[:, 0] / (a[:, 0] - a[:, 2]))[:, None]
                p1 = w[:, 0] + (w[:, 1] - w[:, 0]) * f1
                p2 = w[:, 0] + (w[:, 2] - w[:, 0]) * f2
                if number == 1:
                    out.append((own[rows], np.stack([w[:, 0], p1, p2], 1)))
                else:
                    out.append((own[rows], np.stack([p1, w[:, 1], w[:, 2]], 1)))
                    out.append((own[rows], np.stack([p1, w[:, 2], p2], 1)))
            for o, w in out:
                pieces.append((tri[o].repeat(3, 0), w.reshape(-1, 3)))
    corners = np.vstack([p[0] for p in pieces])
    share = np.vstack([p[1] for p in pieces])
    if not len(corners):
        return corners, share, np.zeros((0, 3), int)
    # One point per place: the same old corners with the same shares, whatever triangle asked for it.
    share = np.round(share, 7)
    ids = np.where(share > 0, corners, -1)
    order = np.argsort(ids, axis=1, kind='stable')
    ids, sh = np.take_along_axis(ids, order, 1), np.take_along_axis(share, order, 1)
    row = np.column_stack((ids, np.round(sh * 1e5).astype(np.int64)))
    _, first, back = np.unique(row, axis=0, return_index=True, return_inverse=True)
    faces = back.reshape(-1, 3)
    good = (np.diff(np.sort(faces, axis=1), axis=1) > 0).all(1)
    return corners[first], share[first], faces[good]


def mix(values, corners, share):
    """Any per-point values at the new points."""
    if values is None:
        return None
    out = np.einsum('pc,pcx->px', share, np.asarray(values, float)[corners])
    return out
