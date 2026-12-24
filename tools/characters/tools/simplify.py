"""Bring a heavy model down to what one game piece can hold, instead of refusing it.

Edge collapse after Garland and Heckbert's quadric error, with three rules that matter for a dressed figure:
a point only ever moves onto a neighbour that exists, so its texture place, its colour and its bone weights stay the
author's own; the two sides of a texture seam move together or not at all; open edges only shorten along themselves.
Faces and hands cost more than cloth, small separate pieces (eyes, lashes, buttons) more than large ones.

Many collapses that do not touch each other run in one round, so NumPy does the work in seconds.
"""
import numpy as np
from scipy.sparse import coo_matrix, csr_matrix
from scipy.sparse.csgraph import connected_components

TRIANGLES = 60000            # one piece holds 65,535, and its meshlets need some room under that
POINTS = 65535
PICTURE = .25                # what a millimetre of sliding picture weighs against a millimetre of lost shape


def distinct(x):
    """np.unique of whole numbers. Sorting is several times faster than its hash table once there are a million of them."""
    x = np.sort(x, axis=None)
    return x[np.r_[True, x[1:] != x[:-1]]] if len(x) else x


def planes(p, f):
    """Each triangle's plane as a quadric, weighted by its area."""
    e1, e2 = p[f[:, 1]] - p[f[:, 0]], p[f[:, 2]] - p[f[:, 0]]
    n = np.cross(e1, e2)
    area = np.linalg.norm(n, axis=1)
    n = n / np.maximum(area[:, None], 1e-30)
    return quadric(n, -np.einsum('ij,ij->i', n, p[f[:, 0]]), area / 2)


def quadric(n, d, weight):
    x, y, z = n.T
    return np.stack([x * x, x * y, x * z, x * d, y * y, y * z, y * d, z * z, z * d, d * d], 1) * weight[:, None]


def error(q, p):
    x, y, z = p.T
    return (q[:, 0] * x * x + 2 * q[:, 1] * x * y + 2 * q[:, 2] * x * z + 2 * q[:, 3] * x + q[:, 4] * y * y +
            2 * q[:, 5] * y * z + 2 * q[:, 6] * y + q[:, 7] * z * z + 2 * q[:, 8] * z + q[:, 9])


def slides(p, uv, tri, f, part):
    """How the picture lies on each triangle, as a quadric over place and picture position together (Hoppe 1999): it
    grows when a move would pull the picture along the surface. Measured in lengths on the body, not in picture units."""
    e1, e2 = p[f[:, 1]] - p[f[:, 0]], p[f[:, 2]] - p[f[:, 0]]
    a, b, c = (np.einsum('ij,ij->i', x, y) for x, y in ((e1, e1), (e1, e2), (e2, e2)))
    det = a * c - b * b
    longest = np.maximum(np.maximum(a, c), np.sum((e2 - e1) ** 2, 1))
    fair = det > (.03 * longest) ** 2
    d1, d2 = uv[tri[:, 1]] - uv[tri[:, 0]], uv[tri[:, 2]] - uv[tri[:, 0]]
    div = np.where(fair, det, 1.)[:, None]
    g = [((d1[:, i:i + 1] * c[:, None] - d2[:, i:i + 1] * b[:, None]) * e1 +
          (d2[:, i:i + 1] * a[:, None] - d1[:, i:i + 1] * b[:, None]) * e2) / div for i in range(2)]
    area = np.sqrt(np.maximum(det, 0)) / 2 * fair
    steep = np.sqrt((np.sum(g[0] ** 2, 1) + np.sum(g[1] ** 2, 1)) / 2)
    scale = np.ones(len(f))
    for k in np.unique(part):
        rows = np.flatnonzero((part == k) & fair)
        if len(rows):
            scale[part == k] = 1 / max(float(np.median(steep[rows])), 1e-6)
    # A few triangles with a collapsed picture must not outweigh everything else.
    area = np.where(steep * scale < 8, area, 0)
    at = uv[tri[:, 0]] * scale[:, None]
    out = np.zeros((len(f), 19))
    for i in range(2):
        n = g[i] * scale[:, None]
        d = at[:, i] - np.einsum('ij,ij->i', n, p[f[:, 0]])
        x, y, z = n.T
        out[:, :10] += np.column_stack([x * x, x * y, x * z, x * d, y * y, y * z, y * d, z * z, z * d, d * d])
        out[:, 10 + 4 * i:14 + 4 * i] = np.column_stack([n, d])
    out[:, 18] = 1
    return out * area[:, None], scale


def slip(q, p, uv):
    u, v = uv.T
    return (error(q, p) - 2 * u * (np.einsum('ij,ij->i', q[:, 10:13], p) + q[:, 13]) -
            2 * v * (np.einsum('ij,ij->i', q[:, 14:17], p) + q[:, 17]) + q[:, 18] * (u * u + v * v))


def reduce(attrs, paint, normals, cap=TRIANGLES, report=None):
    """The same parts with at most `cap` triangles. Every remaining point is one of the points that came in."""
    lengths = [len(a[0]) for a in attrs]
    start = np.cumsum([0] + lengths)
    pos = np.vstack([a[0] for a in attrs]).astype(float)
    tri = np.vstack([a[1] + s for a, s in zip(attrs, start)]).astype(np.int64)
    part = np.repeat(np.arange(len(attrs)), [len(a[1]) for a in attrs])
    w = np.vstack([a[3] for a in attrs]) if attrs[0][3] is not None else None
    size = np.ptp(pos, axis=0).max()
    pos = (pos - pos.min(0)) / size
    _, first, cls = np.unique(np.round(pos, 6), axis=0, return_index=True, return_inverse=True)
    cls = cls.ravel()
    p = pos[first]
    count = len(p)
    f = cls[tri]
    good = (f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 2] != f[:, 0])
    tri, part, f = tri[good], part[good], f[good]
    q = np.zeros((count, 10))
    k = planes(p, f)
    for c in range(3):
        np.add.at(q, f[:, c], k)
    # Borders and seams hold their line: a plane upright on the triangle through the edge.
    a = np.concatenate([f[:, 0], f[:, 1], f[:, 2]])
    b = np.concatenate([f[:, 1], f[:, 2], f[:, 0]])
    wa = np.concatenate([tri[:, 0], tri[:, 1], tri[:, 2]])
    wb = np.concatenate([tri[:, 1], tri[:, 2], tri[:, 0]])
    lo, hi = np.minimum(a, b), np.maximum(a, b)
    _, line, many = np.unique(lo * count + hi, return_inverse=True, return_counts=True)
    turned = np.where(a < b, wa, wb), np.where(a < b, wb, wa)
    top, low = np.full((len(many), 2), -1), np.full((len(many), 2), np.iinfo(np.int64).max)
    for c in range(2):
        np.maximum.at(top[:, c], line, turned[c])
        np.minimum.at(low[:, c], line, turned[c])
    seam = (top != low).any(1)
    e = p[b] - p[a]
    n = np.cross(p[f[:, 1]] - p[f[:, 0]], p[f[:, 2]] - p[f[:, 0]])
    side = np.cross(e, np.tile(n, (3, 1)))
    side /= np.maximum(np.linalg.norm(side, axis=1, keepdims=True), 1e-30)
    hold = (many[line] == 1) * 8. + (seam[line] & (many[line] > 1)) * 1.
    k = quadric(side, -np.einsum('ij,ij->i', side, p[a]), hold * np.sum(e * e, 1))
    np.add.at(q, a, k)
    np.add.at(q, b, k)
    # What the eye goes to first keeps its points: about three times as many per area on the head, twice on the hands.
    worth = np.ones(count)
    joint = None
    if w is not None:
        joint = np.zeros((count, w.shape[1]))
        np.add.at(joint, cls, w)
        joint /= np.maximum(joint.sum(1, keepdims=True), 1e-12)
        if w.shape[1] == 17:
            worth += 30 * joint[:, 4] + 8 * (joint[:, 7] + joint[:, 10])
    graph = coo_matrix((np.ones(len(f) * 3, 'i1'), (a, b)), shape=(count, count))
    _, comp = connected_components(graph, directed=False)
    faces = np.bincount(comp[f[:, 0]], minlength=comp.max() + 1)
    worth *= np.where(faces[comp] < 1200, 4., 1.)
    uv = np.vstack([x[2] for x in attrs]).astype(float)
    k, scale = slides(p, uv, tri, f, part)
    qt = np.zeros((len(cls), 19))
    lay = np.ones(len(cls))
    for c in range(3):
        np.add.at(qt, tri[:, c], k)
        lay[tri[:, c]] = scale
    lay = uv * lay[:, None]

    copies = np.bincount(cls[distinct(tri)], minlength=count)
    rounds = 0
    free = False                 # when nothing else is left, seams may give way too
    used = len(distinct(tri))
    while len(f) > cap or used > POINTS:
        rounds += 1
        if rounds > 400:
            raise ValueError('too many triangles, reduce to %d or fewer' % cap)
        # Every ordered pair of corners of every triangle: point a could move onto b.
        turn, other = (0, 1, 2, 1, 2, 0), (1, 2, 0, 0, 1, 2)
        ab, shared = np.unique(np.concatenate([f[:, x] * count + f[:, y] for x, y in zip(turn, other)]),
                               return_counts=True)
        ea, eb = ab // count, ab % count
        row = np.r_[0, np.flatnonzero(ea[1:] != ea[:-1]) + 1]           # edges are sorted by a
        # Each copy of a along its seams needs exactly one copy of b to go to.
        pair = distinct(np.concatenate([tri[:, x] * len(cls) + tri[:, y] for x, y in zip(turn, other)]))
        pa, pb = pair // len(cls), pair % len(cls)
        edge = np.searchsorted(ab, cls[pa] * count + cls[pb])
        ways = np.bincount(edge, minlength=len(ab))
        own = np.bincount(distinct(edge * len(cls) + pa) // len(cls), minlength=len(ab))
        border = np.zeros(count, bool)
        border[ea[shared == 1]] = True
        ok = (shared <= 2) & (~border[ea] | (shared == 1)) & ((own == copies[ea]) & (ways == own) | free)
        cost = np.full(len(ab), np.inf)
        rows = np.flatnonzero(ok)
        for part_rows in np.array_split(rows, len(rows) // 500000 + 1):
            u, v = ea[part_rows], eb[part_rows]
            length = np.sum((p[u] - p[v]) ** 2, 1)
            c = error(q[u] + q[v], p[v]).clip(0) + 1e-5 * length * length
            if joint is not None:
                c += .02 * length * length * np.sum((joint[u] - joint[v]) ** 2, 1)
            cost[part_rows] = c
        for some in np.array_split(np.flatnonzero(ok[edge]), len(pa) // 500000 + 1):
            u, v = pa[some], pb[some]
            c = slip(qt[u] + qt[v], p[cls[v]], lay[v]).clip(0)
            cost += PICTURE * np.bincount(edge[some], c, len(ab))
        cost *= worth[ea]
        need = max((len(f) - cap + 1) // 2, used - POINTS, 1)
        near = csr_matrix((np.ones(len(ab), np.int32), eb, np.r_[0, np.cumsum(np.bincount(ea, minlength=count))]),
                          shape=(count, count))
        choice = np.full(count, -1)
        price = np.full(count, np.inf)

        def best(points):
            """The cheapest move of each of these points."""
            for i in points:
                r = near.indptr[i], near.indptr[i + 1]
                k = r[0] + int(np.argmin(cost[r[0]:r[1]]))
                price[i] = cost[k]
                choice[i] = k if np.isfinite(cost[k]) else -1
        low = np.minimum.reduceat(cost, row)
        hit = np.flatnonzero((cost == np.repeat(low, np.diff(np.r_[row, len(ab)]))) & np.isfinite(cost))
        hit = hit[np.r_[True, ea[hit][1:] != ea[hit][:-1]]] if len(hit) else hit
        choice[ea[hit]], price[ea[hit]] = hit, cost[hit]
        able = np.flatnonzero(np.isfinite(price))
        pool = able[np.argsort(price[able], kind='stable')][:int(need * 2.5) + 2000]
        inside = np.zeros(count, bool)
        check = pool
        for attempt in range(4):
            inside[:] = False
            inside[check] = True
            # Collapsing an edge whose ends share more neighbours than its triangles would fold the surface.
            goal = eb[choice[check]]
            both = np.asarray(near[check].multiply(near[goal]).sum(1)).ravel()
            wrong = both != shared[choice[check]]
            corner = inside[f]
            r, c = np.nonzero(corner)
            who = f[r, c]
            aim = eb[choice[who]]
            stay = (f[r] != aim[:, None]).all(1)
            r, c, who, aim = r[stay], c[stay], who[stay], aim[stay]
            old = p[f[r]]
            fresh = old.copy()
            fresh[np.arange(len(r)), c] = p[aim]
            n0 = np.cross(old[:, 1] - old[:, 0], old[:, 2] - old[:, 0])
            n1 = np.cross(fresh[:, 1] - fresh[:, 0], fresh[:, 2] - fresh[:, 0])
            l0, l1 = np.linalg.norm(n0, axis=1), np.linalg.norm(n1, axis=1)
            wide = np.max(np.sum((fresh[:, [1, 2, 0]] - fresh) ** 2, 2), 1)
            flip = np.zeros(count, bool)
            flip[who[(np.einsum('ij,ij->i', n0, n1) < .3 * l0 * l1) | (l1 < .02 * wide)]] = True
            wrong |= flip[check]
            again = check[wrong]
            if not len(again):
                break
            cost[choice[again]] = np.inf
            if attempt == 3 or len(again) > 60000:
                price[again], choice[again] = np.inf, -1
                break
            best(again)
            check = again[choice[again] >= 0]
            if not len(check):
                break
        pool = pool[np.isfinite(price[pool])]
        if not len(pool):
            if free:
                raise ValueError('too many triangles, reduce to %d or fewer' % cap)
            free = True
            continue
        pool = pool[np.argsort(price[pool], kind='stable')]
        rank = np.full(count, count + 1)
        rank[pool] = np.arange(len(pool))
        beside = np.full(count, count + 1)
        beside[ea[row]] = np.minimum.reduceat(rank[eb], row)
        pick = pool[rank[pool] < beside[pool]][:need]               # no two neighbours in one round
        chosen = np.zeros(len(ab), bool)
        chosen[choice[pick]] = True
        move = np.arange(len(cls))
        rows = chosen[edge]
        move[pa[rows]] = pb[rows]
        if free:                                                    # a seam that opens: the nearest copy of b
            mark = np.zeros(count, bool)
            mark[pick] = True
            spare = distinct(tri[mark[f].any(1)])
            spare = spare[mark[cls[spare]]]
            corner = distinct(f.ravel() * len(cls) + tri.ravel())  # the points in use, sorted by their place
            owner, point = corner // len(cls), corner % len(cls)
            goal = eb[choice[cls[spare]]]
            for s, a, b in zip(spare, np.searchsorted(owner, goal), np.searchsorted(owner, goal, 'right')):
                twin = point[a:b]
                move[s] = twin[np.argmin(np.sum((uv[twin] - uv[s]) ** 2, 1))]
        np.add.at(q, eb[choice[pick]], q[pick])
        np.add.at(qt, pb[rows], qt[pa[rows]])
        tri = move[tri]
        f = cls[tri]
        good = (f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 2] != f[:, 0])
        tri, part, f = tri[good], part[good], f[good]
        left = distinct(tri)
        used = len(left)
        copies = np.bincount(cls[left], minlength=count)
        if report is not None:
            report(rounds, len(f), used)
    out, tint, shade = [], [], []
    for i, one in enumerate(attrs):
        rows = tri[part == i] - start[i]
        keep, local = np.unique(rows, return_inverse=True)
        if not len(rows):
            continue
        out.append((one[0][keep], local.reshape(-1, 3), one[2][keep], None if one[3] is None else one[3][keep], one[4]))
        tint.append(None if paint[i] is None else paint[i][keep])
        if normals is not None:
            shade.append(normals[i][keep])
    return out, tint, shade if normals is not None else None

