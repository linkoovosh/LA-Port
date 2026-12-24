"""Body-conforming fit of an outside model to the WEARER'S BODY (GTA VI ped body pieces), plus fit metrics.

Body = the ped's own skin meshes in the clothing mesh space (Z up, front -y, same space as every shop top):
  upper body hand_<sex>_000_nude_cull+hi (metapeds_hand.rpf; slot 13 byte1 = 0x01 torso/shoulders, 0x3b arms,
  0x0a waist), lower body feet_<sex>_000_nude_cull+hi, head (mr1: player_story000_01_head_mr1_cau_000_m+hi).

Pipeline (fit_body):
  1. placement
     worn model  : the old box fit against the host shell, no push (landmark box: torso width + collar height).
     flat model  : (laid flat like the Poly Haven life jacket: depth/width < 0.4 at mid height) folded over the
                   wearer's shoulder line onto a proxy of his torso (fold_flat). GUESS F1 (see fold_flat).
  2. conform (non-rigid ICP, coarse to fine; Amberg et al. 2007 "Optimal step nonrigid ICP algorithms for surface
     registration"): the model's INNER surface (normals facing the body) gets targets on the body surface plus a
     clearance (closest point on the torso triangles, exact point-triangle test: Ericson 2005, 5.1.5); every vertex
     follows a Gaussian-weighted blend of its nearest inner vertices' local rigid moves (translation to the target +
     the rotation turning the inner normal onto the body normal) = embedded deformation (Sumner, Schmid, Pauly 2007)
     with RBF/Shepard weights (de Boer, van der Schoot, Bijl 2007, "Mesh deformation based on radial basis function
     interpolation"); so the outer surface keeps the model's own thickness and detail (design-preserving garment
     transfer: Brouet, Sheffer, Boissieux, Cani 2012). The displacement is Laplacian-smoothed over the welded mesh
     (Botsch & Sorkine 2008, "On linear variational surface deformation methods").
  3. collision push-out against the whole body (torso, arms, legs, head): signed distance by the closest point and
     the interpolated vertex normal there; pushed out along the body normal, push spread over the welded mesh
     (8 rounds), then a hard projection of what is left, so no vertex stays more than 2 mm inside.
  4. metrics: vertices inside the body (> 2 mm), inner-surface gap (median / max), shoulder-line distance (both
     sides), body coverage per zone by the import and by the host, hidden body (host covers, import does not).
"""
import numpy as np
from scipy.spatial import cKDTree

TORSO_GROUPS = (0x01, 0x0a)   # hand_*_nude_cull slot 13 byte1; 0x3b = arms
ARM_GROUP = 0x3b


# ------------------------------------------------------------------ geometry helpers

def closest_on_tris(p, a, b, c):
    """Exact closest point on triangles (Ericson, Real-Time Collision Detection 5.1.5), broadcast over leading axes.
    -> barycentrics (..., 3)."""
    ab, ac, ap = b - a, c - a, p - a
    d1, d2 = (ab * ap).sum(-1), (ac * ap).sum(-1)
    bp = p - b
    d3, d4 = (ab * bp).sum(-1), (ac * bp).sum(-1)
    cp = p - c
    d5, d6 = (ab * cp).sum(-1), (ac * cp).sum(-1)
    va = d3 * d6 - d5 * d4
    vb = d5 * d2 - d1 * d6
    vc = d1 * d4 - d3 * d2
    den = va + vb + vc
    den = np.where(np.abs(den) < 1e-30, 1e-30, den)
    v, w = vb / den, vc / den
    bary = np.stack([1 - v - w, v, w], -1)

    def put(mask, b0, b1, b2):
        nonlocal bary
        if not np.any(mask):
            return
        nb = np.stack([np.broadcast_to(b0, mask.shape), np.broadcast_to(b1, mask.shape),
                       np.broadcast_to(b2, mask.shape)], -1)
        bary = np.where(mask[..., None], nb, bary)
    with np.errstate(divide='ignore', invalid='ignore'):
        # Ericson's tests in reverse priority (the first matching test there wins, so it is applied last here)
        e1, e2 = d4 - d3, d5 - d6
        wbc = np.nan_to_num(e1 / (e1 + e2))
        put((va <= 0) & (e1 >= 0) & (e2 >= 0), 0.0, 1 - wbc, wbc)
        wac = np.nan_to_num(d2 / (d2 - d6))
        put((vb <= 0) & (d2 >= 0) & (d6 <= 0), 1 - wac, 0.0, wac)
        put((d6 >= 0) & (d5 <= d6), 0.0, 0.0, 1.0)
        vab = np.nan_to_num(d1 / (d1 - d3))
        put((vc <= 0) & (d1 >= 0) & (d3 <= 0), 1 - vab, vab, 0.0)
        put((d3 >= 0) & (d4 <= d3), 0.0, 1.0, 0.0)
        put((d1 <= 0) & (d2 <= 0), 1.0, 0.0, 0.0)
    return bary


def vertex_normals(V, F):
    fn = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    n = np.zeros_like(V)
    for c in range(3):
        np.add.at(n, F[:, c], fn)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)


class Surface:
    """Triangle surface with closest-point queries (candidate faces by centroid k-NN, exact point-triangle test)."""

    def __init__(self, V, F, VN=None, k=16):
        self.V = np.asarray(V, np.float64)
        self.F = np.asarray(F, np.int64)
        self.VN = vertex_normals(self.V, self.F) if VN is None else VN
        self.k = min(k, len(self.F))
        cen = self.V[self.F].mean(1)
        self.rad = np.linalg.norm(self.V[self.F] - cen[:, None], axis=2).max(1)
        self.tree = cKDTree(cen)

    def closest(self, P, chunk=4096):
        """-> (q points, interpolated unit normal at q, signed distance (+ = outside), face id, barycentrics)."""
        P = np.asarray(P, np.float64)
        n = len(P)
        Q = np.empty((n, 3))
        NQ = np.empty((n, 3))
        SD = np.empty(n)
        FI = np.empty(n, np.int64)
        BA = np.empty((n, 3))
        for s in range(0, n, chunk):
            p = P[s:s + chunk]
            _, cand = self.tree.query(p, k=self.k)
            cand = cand.reshape(len(p), -1)
            tri = self.V[self.F[cand]]                      # m,k,3,3
            bary = closest_on_tris(p[:, None], tri[:, :, 0], tri[:, :, 1], tri[:, :, 2])
            q = (bary[..., None] * tri).sum(2)
            d = np.linalg.norm(q - p[:, None], axis=2)
            j = np.argmin(d, 1)
            r = np.arange(len(p))
            f = cand[r, j]
            b = bary[r, j]
            qq = q[r, j]
            nq = (b[:, :, None] * self.VN[self.F[f]]).sum(1)
            nq /= np.maximum(np.linalg.norm(nq, axis=1, keepdims=True), 1e-12)
            Q[s:s + chunk], NQ[s:s + chunk], FI[s:s + chunk], BA[s:s + chunk] = qq, nq, f, b
            SD[s:s + chunk] = np.sign(((p - qq) * nq).sum(1) + 1e-15) * d[r, j]
        return Q, NQ, SD, FI, BA


def weld_ids(V, tol=1e-5):
    key = np.round(np.asarray(V) / tol).astype(np.int64)
    _, inv = np.unique(key, axis=0, return_inverse=True)
    return inv.reshape(-1)


def welded_edges(F, wid):
    Fw = wid[F]
    e = np.concatenate([Fw[:, [0, 1]], Fw[:, [1, 2]], Fw[:, [2, 0]]])
    e = e[e[:, 0] != e[:, 1]]
    e = np.unique(np.sort(e, 1), axis=0)
    return e


def smooth_field(X, e, nw, rounds=2, lam=0.5, fixed=None):
    """Laplacian (umbrella) smoothing of a per-welded-vertex field X (nw, d) over edges e."""
    X = X.copy()
    deg = np.bincount(e.ravel(), minlength=nw).astype(np.float64)
    for _ in range(rounds):
        acc = np.zeros_like(X)
        np.add.at(acc, e[:, 0], X[e[:, 1]])
        np.add.at(acc, e[:, 1], X[e[:, 0]])
        avg = acc / np.maximum(deg, 1)[:, None]
        new = X + lam * (avg - X) * (deg > 0)[:, None]
        if fixed is not None:
            new[fixed] = X[fixed]
        X = new
    return X


def to_welded(Xv, wid, nw):
    acc = np.zeros((nw,) + Xv.shape[1:])
    np.add.at(acc, wid, Xv)
    cnt = np.bincount(wid, minlength=nw).astype(np.float64)
    return acc / np.maximum(cnt, 1).reshape((-1,) + (1,) * (Xv.ndim - 1))


def rot_between(a, b, max_angle=np.pi / 3):
    """Rotation matrices (n,3,3) turning unit vectors a onto b (Rodrigues), angle capped."""
    a = a / np.maximum(np.linalg.norm(a, axis=1, keepdims=True), 1e-12)
    b = b / np.maximum(np.linalg.norm(b, axis=1, keepdims=True), 1e-12)
    ax = np.cross(a, b)
    s = np.linalg.norm(ax, axis=1)
    c = np.clip((a * b).sum(1), -1, 1)
    ang = np.minimum(np.arctan2(s, c), max_angle)
    k = ax / np.maximum(s, 1e-12)[:, None]
    K = np.zeros((len(a), 3, 3))
    K[:, 0, 1], K[:, 0, 2], K[:, 1, 0] = -k[:, 2], k[:, 1], k[:, 2]
    K[:, 1, 2], K[:, 2, 0], K[:, 2, 1] = -k[:, 0], -k[:, 1], k[:, 0]
    sa, ca = np.sin(ang)[:, None, None], np.cos(ang)[:, None, None]
    R = np.eye(3)[None] + sa * K + (1 - ca) * (K @ K)
    R[s < 1e-9] = np.eye(3)
    return R


# ------------------------------------------------------------------ the body

class Body:
    """The wearer's skin. parts: list of (name, decoded geometry G); hand_* carries the torso/arm groups."""

    def __init__(self, parts):
        Vs, Fs, grp, part = [], [], [], []
        nb = 0
        for name, G in parts:
            P = G['pos'].astype(np.float64)
            Vs.append(P)
            Fs.append(G['tris'].astype(np.int64) + nb)
            if name.startswith('hand_') and G.get('regions') is not None:
                g = G['regions'][:, 1].astype(np.int64)
            elif name.startswith('feet_'):
                g = np.full(len(P), 0x100)
            else:
                g = np.full(len(P), 0x200)       # head
            grp.append(g)
            part.append(np.full(len(P), len(part)))
            nb += len(P)
        self.names = [n for n, _ in parts]
        self.V = np.concatenate(Vs)
        self.F = np.concatenate(Fs)
        self.grp = np.concatenate(grp)
        self.part = np.concatenate(part)
        VN = vertex_normals(self.V, self.F)
        # orientation: skin normals must point away from the body axis (x=0, y=centre)
        cy = np.median(self.V[:, 1])
        out = np.stack([self.V[:, 0], self.V[:, 1] - cy, np.zeros(len(self.V))], 1)
        if (VN * out).sum(1).mean() < 0:
            self.F = self.F[:, ::-1].copy()
            VN = -VN
        self.VN = VN
        self.all = Surface(self.V, self.F, VN)
        fg = self.grp[self.F]
        hand_torso = np.isin(fg, TORSO_GROUPS).all(1)
        feet_upper = (fg == 0x100).all(1) & (self.V[self.F][:, :, 2].mean(1) > self._hand_zmin() - 0.12)
        self.torso_faces = np.where(hand_torso | feet_upper)[0]
        self.torso = Surface(self.V, self.F[self.torso_faces], VN)
        self.lm = self.landmarks()

    def _hand_zmin(self):
        m = np.isin(self.grp, TORSO_GROUPS)
        return float(self.V[m, 2].min()) if m.any() else float(self.V[:, 2].min())

    def landmarks(self):
        V, g = self.V, self.grp
        tor = np.isin(g, TORSO_GROUPS)
        T = V[tor]
        lm = {}
        ztop = float(T[:, 2].max())
        # neck: the stump ring = torso vertices in the top 1 cm
        nk = T[T[:, 2] > ztop - 0.01]
        lm['neck_top'] = ztop
        lm['neck_hw'] = float(np.percentile(np.abs(nk[:, 0]), 90))
        nk2 = T[(T[:, 2] > ztop - 0.04) & (np.abs(T[:, 0]) < lm['neck_hw'] * 0.6)]
        lm['neck_y'] = float((nk2[:, 1].min() + nk2[:, 1].max()) / 2) if len(nk2) else 0.0
        # the stump ring is cut on a slant, its y span is not the neck depth: GUESS N1 neck half-depth = 0.75 x half-width
        lm['neck_hd'] = 0.75 * lm['neck_hw']
        # half-width profile of the torso group from the top down: it widens over the shoulders/deltoids (group
        # 0x01 runs onto the upper arm), then drops where the arms separate = the armpit; chest = just below it
        zs = np.round(np.arange(ztop, T[:, 2].min(), -0.01), 4)
        hw = np.array([np.abs(T[np.abs(T[:, 2] - z) < 0.006, 0]).max() if (np.abs(T[:, 2] - z) < 0.006).any()
                       else np.nan for z in zs])
        im = int(np.nanargmax(hw))
        below = np.where((np.arange(len(zs)) > im) & (hw < 0.55 * hw[im]))[0]
        ic = int(below[0]) if len(below) else min(im + 8, len(zs) - 1)
        lm['armpit_z'] = float(zs[ic])
        lm['chest_z'] = float(zs[ic])
        lm['chest_hw'] = float(np.nanmax(hw[ic:ic + 7]))
        lo = int(np.searchsorted(-zs, -(T[:, 2].min() + 0.06)))
        seg = hw[ic + 3:max(lo, ic + 4)]
        iw = ic + 3 + int(np.nanargmin(seg)) if len(seg) and np.isfinite(seg).any() else ic
        lm['waist_z'], lm['waist_hw'] = float(zs[iw]), float(hw[iw])
        s = T[np.abs(T[:, 2] - lm['chest_z']) < 0.01]
        lm['chest_y'] = [float(s[:, 1].min()), float(s[:, 1].max())]
        # shoulder line (crest): per |x| the top of the torso and its y (running median of 3 against the ragged
        # neck ring), from the centre to the shoulder tip
        xs = np.arange(0.0, 0.32, 0.01)
        cr = []
        for x in xs:
            s = T[np.abs(np.abs(T[:, 0]) - x) < 0.008]
            if len(s) < 3:
                cr.append((x, np.nan, np.nan))
                continue
            j = np.argmax(s[:, 2])
            cr.append((x, s[j, 2], s[j, 1]))
        cr = np.array(cr)
        ok = np.isfinite(cr[:, 1])
        cr = cr[ok]
        for c in (1, 2):
            v = cr[:, c].copy()
            cr[1:-1, c] = np.median(np.stack([v[:-2], v[1:-1], v[2:]]), 0)
        lm['crest'] = cr.tolist()
        # shoulder tip: first x outside the neck where the crest is 6 cm under its value next to the neck
        cz = np.interp(lm['neck_hw'] + 0.02, cr[:, 0], cr[:, 1])
        tip = cr[(cr[:, 0] > lm['neck_hw'] + 0.02) & (cr[:, 1] < cz - 0.06)]
        lm['shoulder_hw'] = float(tip[0, 0]) if len(tip) else float(cr[:, 0].max())
        return lm

    def crest(self, x):
        """Shoulder-line height and y at lateral position(s) x (symmetric); inside the neck the value at its edge."""
        cr = np.asarray(self.lm['crest'])
        ax = np.clip(np.abs(x), self.lm['neck_hw'] + 0.02, cr[:, 0].max())
        return np.interp(ax, cr[:, 0], cr[:, 1]), np.interp(ax, cr[:, 0], cr[:, 2])

    def torso_depth(self, x, z):
        """Front/back y of the torso at (x, z) (nearest torso vertices in a 3 cm window), vectorised loop."""
        T = self.V[np.isin(self.grp, TORSO_GROUPS)]
        tree = cKDTree(T[:, [0, 2]])
        out = np.empty((len(x), 2))
        for i, nb in enumerate(tree.query_ball_point(np.stack([x, z], 1), 0.03)):
            if not nb:
                out[i] = (np.nan, np.nan)
            else:
                out[i] = (T[nb, 1].min(), T[nb, 1].max())
        return out


# ------------------------------------------------------------------ placement of flat models

def is_flat(V):
    z0, z1 = V[:, 2].min(), V[:, 2].max()
    mid = V[np.abs(V[:, 2] - (z0 + z1) / 2) < 0.1 * (z1 - z0)]
    if len(mid) < 10:
        mid = V
    w = np.ptp(mid[:, 0])
    d = np.ptp(mid[:, 1])
    return d / max(w, 1e-9) < 0.4, float(d / max(w, 1e-9))


def xz_mask(V, F, res):
    """Front-view coverage mask of a mesh in the x-z plane: (mask HxW bool, x0, z1, res)."""
    x0, x1 = V[:, 0].min(), V[:, 0].max()
    z0, z1 = V[:, 2].min(), V[:, 2].max()
    W = int((x1 - x0) / res) + 2
    H = int((z1 - z0) / res) + 2
    M = np.zeros((H, W), bool)
    X = (V[:, 0] - x0) / res
    Y = (z1 - V[:, 2]) / res
    for i, j, k in F:
        xs, ys = (X[i], X[j], X[k]), (Y[i], Y[j], Y[k])
        xa, xb = int(max(min(xs), 0)), int(min(max(xs), W - 1)) + 1
        ya, yb = int(max(min(ys), 0)), int(min(max(ys), H - 1)) + 1
        den = (ys[1] - ys[2]) * (xs[0] - xs[2]) + (xs[2] - xs[1]) * (ys[0] - ys[2])
        if abs(den) < 1e-12:
            continue
        gx, gy = np.meshgrid(np.arange(xa, xb) + 0.5, np.arange(ya, yb) + 0.5)
        w0 = ((ys[1] - ys[2]) * (gx - xs[2]) + (xs[2] - xs[1]) * (gy - ys[2])) / den
        w1 = ((ys[2] - ys[0]) * (gx - xs[2]) + (xs[0] - xs[2]) * (gy - ys[2])) / den
        ins = (w0 >= -0.02) & (w1 >= -0.02) & (1 - w0 - w1 >= -0.02)
        M[ya:yb, xa:xb] |= ins
    return M, x0, z1, res


def find_neck_hole(V, F):
    """A neck opening in a flat model: the topmost gap on the centre line that has material above it.
    -> dict(top z, half-width x at 3 % height under the top, centre x) or None."""
    res = np.ptp(V[:, 0]) / 300
    M, x0, z1, res = xz_mask(V, F, res)
    cx = (V[:, 0].min() + V[:, 0].max()) / 2
    c = int((cx - x0) / res)
    col = M[:, max(c - 1, 0):c + 2].any(1)
    rows = np.where(col)[0]
    if not len(rows):
        return None
    top = rows[0]
    gap = np.where(~col[top:])[0]
    if not len(gap):
        return None
    g0 = top + gap[0]                         # first empty row under the top material
    ht = z1 - g0 * res
    if ht < V[:, 2].min() + 0.25 * np.ptp(V[:, 2]):
        return None
    r = min(g0 + max(int(0.03 * np.ptp(V[:, 2]) / res), 2), M.shape[0] - 1)
    row = M[r]
    lft = np.where(row[:c])[0]
    rgt = np.where(row[c:])[0]
    if not len(lft) or not len(rgt):
        return None
    hw = ((c + rgt[0]) - lft[-1]) * res / 2
    return dict(top=float(ht), hw=float(hw), cx=float(cx))


def fold_flat(V, N, F, body, host_zmin, clear=0.008):
    """GUESS F1: a flat-laid garment is worn by folding it over the shoulder line: its +y face (the face away from
    the viewer of a front-view layout; the life jacket's buckles are on -y) goes against the body, the part above
    the fold line goes down the back, the rest down the front.
    fold line : a neck opening (find_neck_hole) is centred on the neck: fold = hole top - neck half-depth / scale
                (the hole's closed end lies behind the neck); no hole -> the top edge (everything on the front).
    scale     : geometric mean of the height fit (front length = shoulder line down to the host's hem) and the
                width fit (sheet half-width = the arc from the chest centre to the side), GUESS F2.
    neck      : a hole narrower than the neck is opened: both halves move apart (the band over the hole stretches).
    proxy     : the inner face is laid on a capsule around the shoulder line (half-circle over the shoulders of
                half the torso depth, flat front/back below, rounded sides); conform() then puts it on the body.
    -> V (placed), inner mask, info."""
    lm = body.lm
    V = V.copy()
    cx = (V[:, 0].min() + V[:, 0].max()) / 2
    V[:, 0] -= cx
    hole = find_neck_hole(np.c_[V[:, 0], V[:, 1], V[:, 2]], F)
    zmin, zmax = V[:, 2].min(), V[:, 2].max()
    y_in = V[:, 1].max()
    Wh = max(V[:, 0].max(), -V[:, 0].min())
    # torso proxy numbers
    yf, yb = lm['chest_y']
    a = lm['chest_hw'] + clear
    bdep = (yb - yf) / 2 + clear
    arc_q = (a - bdep) + np.pi / 2 * bdep               # chest centre -> side along a stadium section
    zc_mid, _ = body.crest(lm['neck_hw'] + 0.06)
    yc_chest = (yf + yb) / 2
    rho = bdep
    # GUESS F2: the front reaches the natural waist (not lower than the host's hem)
    front_body = (zc_mid - rho - max(lm['waist_z'], host_zmin)) + np.pi / 2 * rho
    if hole:
        nhd = lm['neck_hd'] + clear
        s_h = None
        # solve fold so that (fold - zmin) * s = front_body with fold = top - nhd / s  ->  s = (front_body + nhd) / (top - zmin)
        s_h = (front_body + nhd) / max(hole['top'] - zmin, 1e-9)
        open_ = None
        s_w = max(arc_q - (lm['neck_hw'] + clear), 0.05) / max(Wh - hole['hw'], 1e-9)
    else:
        s_h = front_body / max(zmax - zmin, 1e-9)
        s_w = arc_q / max(Wh, 1e-9)
    s = float(np.sqrt(s_h * s_w))
    if hole:
        fold = hole['top'] - (lm['neck_hd'] + clear) / s
        open_ = max(0.0, lm['neck_hw'] + clear - s * hole['hw'])
        hw_h = hole['hw']
    else:
        fold, open_, hw_h = zmax, 0.0, 0.0
    # sheet coordinates
    ax = np.abs(V[:, 0])
    lat = s * V[:, 0]
    if open_ > 0:
        sh = np.where(ax >= hw_h, open_, open_ * ax / max(hw_h, 1e-9))
        lat = lat + np.sign(V[:, 0]) * sh
    d = (fold - V[:, 2]) * s                            # > 0 front, < 0 back
    h = (y_in - V[:, 1]) * s                            # height above the inner face
    zc, _ = body.crest(lat)
    yc = np.full(len(lat), yc_chest)                    # proxy centred on the chest section
    zc = zc - rho                                       # fold axis height
    rr = rho + h                                        # radius of this layer around the fold axis
    arc = np.pi / 2 * rho
    alpha = np.clip(d / rho, -np.pi / 2, np.pi / 2)
    P = np.empty_like(V)
    P[:, 0] = lat
    P[:, 1] = yc - rr * np.sin(alpha)
    P[:, 2] = zc + rr * np.cos(alpha)
    below = np.abs(d) > arc
    P[below, 2] = zc[below] - (np.abs(d[below]) - arc)
    # rounded sides (stadium) for the parts on the front/back planes, faded in over the shoulder
    k = np.sin(np.abs(alpha)) ** 2
    flat_half = max(a - bdep, 0.02)
    u = np.abs(lat)
    beyond = u > flat_half
    beta = np.where(beyond, (u - flat_half) / np.maximum(rr, 1e-6), 0.0)
    beta = np.minimum(beta, np.pi * 0.75)
    xs = np.where(beyond, flat_half + rr * np.sin(beta), u)
    ys = np.where(beyond, rr * np.cos(beta), rr)        # distance from the centre plane
    side = np.sign(d)                                   # + front (-y), - back (+y)
    P[:, 0] = np.sign(lat) * (u + k * (xs - u))
    P[:, 1] = P[:, 1] + k * (-side * ys - (P[:, 1] - yc)) * beyond
    # inner face: normals that faced +y in the layout and lie near the inner side
    thick = h.max()
    inner = (N[:, 1] > 0.5) & (h < 0.35 * thick)
    info = dict(layout='flat-fold', scale=round(s, 4), scale_h=round(float(s_h), 4), scale_w=round(float(s_w), 4),
                fold_z_model=round(float(fold + 0), 4), neck_hole=hole, neck_open=round(float(open_), 4),
                thickness=round(float(thick), 4), inner=int(inner.sum()))
    return P, inner, info


# ------------------------------------------------------------------ conform + push-out

def conform(V, F, inner, body, wid, clear=0.008, gap_max=0.012, sigmas=(0.06, 0.04, 0.025, 0.015), knn=16,
            log=None):
    """Non-rigid ICP of the inner surface onto the torso, everything else following (see module doc)."""
    V = V.copy()
    nw = wid.max() + 1
    e = welded_edges(F, wid)
    for sig in sigmas:
        Vn = vertex_normals(V, F)
        Vn = to_welded(Vn, wid, nw)[wid]
        Vn /= np.maximum(np.linalg.norm(Vn, axis=1, keepdims=True), 1e-12)
        ci = np.where(inner)[0]
        c = V[ci]
        q, nq, sd, _, _ = body.torso.closest(c)
        g = np.clip(sd, clear, gap_max)
        t = q + nq * g[:, None]
        # inner normal should point into the body: n_inner -> -nq
        ni = Vn[ci]
        flip = (ni * (q - c)).sum(1) < 0
        ni = np.where(flip[:, None], -ni, ni)
        R = rot_between(ni, -nq, max_angle=np.pi / 4)
        tree = cKDTree(c)
        kk = min(knn, len(c))
        dist, idx = tree.query(V, k=kk)
        dist, idx = dist.reshape(len(V), -1), idx.reshape(len(V), -1)
        w = np.exp(-(dist ** 2) / (2 * sig ** 2)) + 1e-12
        w /= w.sum(1, keepdims=True)
        rel = V[:, None, :] - c[idx]                                  # n,k,3
        moved = t[idx] + np.einsum('nkij,nkj->nki', R[idx], rel)
        Vnew = (w[..., None] * moved).sum(1)
        disp = to_welded(Vnew - V, wid, nw)
        disp = smooth_field(disp, e, nw, rounds=2, lam=0.5)
        V = V + disp[wid]
        if log is not None:
            log.append(dict(sigma=sig, inner_gap_med=round(float(np.median(np.abs(sd))), 4),
                            inner_gap_max=round(float(np.abs(sd).max()), 4)))
    return V


def push_out_body(V, F, body, wid, clear=0.004, hard=0.002, rounds=10):
    """Keep every vertex outside the whole body: push along the body normal, spread over the welded mesh, then
    hard-project the rest to `hard` outside."""
    V = V.copy()
    nw = wid.max() + 1
    e = welded_edges(F, wid)
    Vw = to_welded(V, wid, nw)
    rep = np.zeros(nw, np.int64)
    rep[wid] = np.arange(len(V))
    moved = np.zeros(nw, bool)
    for _ in range(rounds):
        q, nq, sd, _, _ = body.all.closest(Vw)
        bad = sd < clear
        if not bad.any():
            break
        moved |= bad
        disp = np.zeros_like(Vw)
        disp[bad] = (clear - sd[bad])[:, None] * nq[bad]
        sm = smooth_field(disp, e, nw, rounds=3, lam=0.5)
        # keep at least each bad vertex's own push, neighbours follow by the smoothed field
        sm[bad] = np.where((np.linalg.norm(sm[bad], axis=1) < np.linalg.norm(disp[bad], axis=1))[:, None],
                           disp[bad], sm[bad])
        Vw = Vw + sm
    q, nq, sd, _, _ = body.all.closest(Vw)
    bad = sd < hard
    Vw[bad] = q[bad] + nq[bad] * hard
    moved |= bad
    return Vw[wid], int(moved.sum())


# ------------------------------------------------------------------ metrics

def coverage(body, P, reach=0.10, cone=0.35):
    """Body vertices covered by points P: some point within `reach` in front of the skin (along its normal)."""
    tree = cKDTree(P)
    d, k = tree.query(body.V, k=8, distance_upper_bound=reach)
    cov = np.zeros(len(body.V), bool)
    for j in range(d.shape[1]):
        ok = np.isfinite(d[:, j])
        if not ok.any():
            continue
        v = P[np.minimum(k[ok, j], len(P) - 1)] - body.V[ok]
        dn = (v * body.VN[ok]).sum(1)
        cov[np.where(ok)[0][dn > cone * np.linalg.norm(v, axis=1)]] = True
    return cov


def ray_hits(P, D, V, F, reach=0.15, step=0.01, k=12, chunk=256):
    """bool per ray: does P + t*D (1e-4 < t <= reach, D unit) hit a triangle of (V, F)? Moller & Trumbore (1997)
    ray-triangle test on candidate faces = the k nearest face centroids at samples every `step` along the ray
    (a face crossing the ray at t0 has its centroid within its radius of the sample nearest t0)."""
    V = np.asarray(V, np.float64)
    F = np.asarray(F, np.int64)
    P = np.asarray(P, np.float64)
    D = np.asarray(D, np.float64)
    hit = np.zeros(len(P), bool)
    if not len(F) or not len(P):
        return hit
    tree = cKDTree(V[F].mean(1))
    k = min(k, len(F))
    ts = np.arange(0.0, reach + step, step)
    for s in range(0, len(P), chunk):
        p, d = P[s:s + chunk], D[s:s + chunk]
        C = np.concatenate([tree.query(p + t * d, k=k)[1].reshape(len(p), -1) for t in ts], 1)
        C = np.sort(C, 1)
        a, b, c = V[F[C, 0]], V[F[C, 1]], V[F[C, 2]]
        e1, e2 = b - a, c - a
        pv = np.cross(d[:, None], e2)
        det = (e1 * pv).sum(-1)
        ok = np.abs(det) > 1e-14
        inv = np.where(ok, 1.0 / np.where(ok, det, 1.0), 0.0)
        tv = p[:, None] - a
        u = (tv * pv).sum(-1) * inv
        qv = np.cross(tv, e1)
        v = (d[:, None] * qv).sum(-1) * inv
        t = (e2 * qv).sum(-1) * inv
        h = ok & (u >= -1e-6) & (v >= -1e-6) & (u + v <= 1 + 1e-6) & (t > 1e-4) & (t <= reach)
        hit[s:s + chunk] = h.any(1)
    return hit


def ray_cover(body, V, F, reach=0.15, idx=None):
    """Body vertices a mesh hides when seen straight on: the ray from the skin (1 mm out) along the skin normal hits
    the mesh within `reach`. Stricter than coverage(): a gap between two panels is NOT covered."""
    idx = np.arange(len(body.V)) if idx is None else idx
    out = np.zeros(len(body.V), bool)
    out[idx] = ray_hits(body.V[idx] + body.VN[idx] * 0.001, body.VN[idx], V, F, reach)
    return out


def fill_keep(body, HV, HF, V, F, reach=0.15):
    """Host triangles to keep next to the import (--fill host): every host triangle unless all three corners sit
    over skin the import hides (ray from the corner's closest body point along the skin normal hits the import).
    Where the host covers the body the game draws nothing of the layers under it (culling, HANDOVER-fit.md), so the
    kept host fabric is what stops see-through holes; triangles half under the import's edge stay (overlap)."""
    q, nq, _, _, _ = body.all.closest(HV)
    cov = ray_hits(q + nq * 0.001, nq, V, F, reach)
    return ~cov[np.asarray(HF, np.int64)].all(1)


def zone_table(body, cov):
    names = {0x01: 'torso', 0x0a: 'waist', ARM_GROUP: 'arms', 0x100: 'legs', 0x200: 'head'}
    out = {}
    for g, n in names.items():
        m = body.grp == g
        if m.any():
            out[n] = round(float(cov[m].mean()), 3)
    return out


# Strict segment/triangle crossings in both directions, ignoring coplanar contacts
# and endpoint grazes. A separate test from the normal-based vertex clearance.
def _face_hit(T, U):
    a, b, c = U.transpose(1, 0, 2)
    e, f = b - a, c - a

    def dot(x, y):
        return (x * y).sum(1)

    out = np.zeros(len(a), bool)
    for i in range(3):
        d = T[:, i] - T[:, i - 1]
        h = np.cross(d, f)
        det = dot(e, h)
        inv = np.divide(1., det, where=abs(det) > 1e-14, out=np.zeros(len(det)))
        s = T[:, i - 1] - a
        u = inv * dot(s, h)
        q = np.cross(s, e)
        v, t = inv * dot(d, q), inv * dot(f, q)
        out |= (u > 1e-7) & (v > 1e-7) & (u + v < 1 - 1e-7) & (t > 1e-7) & (t < 1 - 1e-7)
    return out


def cross_faces(A, B):
    if not len(A) or not len(B):
        return np.empty((0, 2), dtype=int)
    x, y = A.mean(1), B.mean(1)
    r = np.linalg.norm(A - x[:, None], axis=2).max(1)
    s = np.linalg.norm(B - y[:, None], axis=2).max(1)
    tree = cKDTree(y)
    pairs = []
    for start in range(0, len(A), 256):
        ids = np.arange(start, min(start + 256, len(A)))
        neighbours = tree.query_ball_point(x[ids], r[ids] + s.max())
        i = np.repeat(ids, list(map(len, neighbours)))
        j = np.asarray([v for line in neighbours for v in line], int)
        good = np.linalg.norm(x[i] - y[j], axis=1) <= r[i] + s[j]
        i, j = i[good], j[good]
        yes = _face_hit(A[i], B[j]) | _face_hit(B[j], A[i])
        pairs.extend(zip(i[yes], j[yes]))
    return np.array(pairs, int).reshape(-1, 2)


def metrics(V, F, body, host=None, fill=None):
    """host = (V, F) of the host item's +hi; fill = (V, F) of the kept host triangles (written file)."""
    q, nq, sd, _, _ = body.all.closest(V)
    m = dict(nv=int(len(V)), inside_2mm=int((sd < -0.002).sum()), inside_0=int((sd < 0).sum()),
             min_sd=round(float(sd.min()), 4))
    near = sd < 0.05
    m['gap_near_median'] = round(float(np.median(sd[near])), 4) if near.any() else None
    # shoulder line: for |x| in [neck_hw + 2 cm, shoulder tip - 2 cm] both sides, the distance from the crest point
    # straight up (+z) to the import (nearest import vertex within a 2 cm column), max over the line
    lm = body.lm
    xs = np.arange(lm['neck_hw'] + 0.02, lm['shoulder_hw'] - 0.019, 0.01)
    res = {}
    for sgn, nm in ((-1, 'right'), (1, 'left')):
        dd = []
        for x in xs:
            zc, yc = body.crest(np.array([x]))
            col = (np.abs(V[:, 0] - sgn * x) < 0.01) & (np.abs(V[:, 1] - yc[0]) < 0.03) & (V[:, 2] > zc[0] - 0.01)
            dd.append(float(V[col, 2].min() - zc[0]) if col.any() else np.inf)
        res[nm] = round(max(dd), 4) if dd else None
    m['shoulder_gap_max'] = res
    # and the plain 3D distance from each shoulder-line point to the nearest import vertex (max over the line)
    tree = cKDTree(V)
    res3 = {}
    for sgn, nm in ((-1, 'right'), (1, 'left')):
        zc, yc = body.crest(xs)
        pts = np.stack([sgn * xs, yc, zc], 1)
        res3[nm] = round(float(tree.query(pts)[0].max()), 4) if len(xs) else None
    m['shoulder_dist_max'] = res3
    m['shoulder_line_x'] = [round(float(xs[0]), 3), round(float(xs[-1]), 3)] if len(xs) else None
    cov = ray_cover(body, V, F)
    m['coverage_import'] = zone_table(body, cov)
    if host is not None:
        hc = ray_cover(body, host[0], host[1])
        m['coverage_host'] = zone_table(body, hc)
        hid = hc & ~cov
        m['hidden_body'] = zone_table(body, hid)          # share of each zone the host hides but the import leaves bare
        m['_hidden_mask'] = hid
        if fill is not None and len(fill[1]):
            fc = ray_cover(body, fill[0], fill[1], idx=np.where(hid)[0])
            m['see_through'] = zone_table(body, hid & ~fc)  # host hides it, neither the import nor the fill covers it
        else:
            m['see_through'] = m['hidden_body']
    m['_cov_mask'] = cov
    return m


# ------------------------------------------------------------------ driver

def fit_body(model_V, model_N, F, body, host_P, host_N, layout='auto', clear=0.008, box_fit=None, log=None):
    """model_V/N in target axes and metres. -> V, N, info."""
    flat, ratio = is_flat(model_V)
    if layout == 'auto':
        layout = 'flat' if flat else 'worn'
    wid = weld_ids(model_V)
    info = dict(layout=layout, depth_width_mid=round(ratio, 3))
    host_zmin = float(host_P[:, 2].min())
    if layout == 'flat':
        V, inner, finfo = fold_flat(model_V, model_N, F, body, host_zmin, clear)
        info.update(finfo)
        gap_max = clear + 0.004
    else:
        V, binfo = box_fit(model_V)
        info.update(binfo)
        q, nq, sd, _, _ = body.torso.closest(V)
        Vn = vertex_normals(V, F)
        inner = (sd < 0.08) & ((Vn * (q - V)).sum(1) > 0.3 * np.abs(sd) + 1e-9)
        gap_max = 0.03
    V0 = V.copy()
    clog = []
    V = conform(V, F, inner, body, wid, clear=clear, gap_max=gap_max, log=clog)
    V, pushed = push_out_body(V, F, body, wid)
    info['conform'] = clog
    info['pushed'] = pushed
    N = vertex_normals(V, F)
    N = to_welded(N, wid, wid.max() + 1)[wid]
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
    # keep the model's own shading where the surface only moved rigidly: rotate the model normal by the local frame
    # change is not tracked; new normals come from the deformed faces (welded, so seams stay smooth)
    f = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    f0 = np.cross(model_V[F[:, 1]] - model_V[F[:, 0]], model_V[F[:, 2]] - model_V[F[:, 0]])
    info['flipped_vs_normals'] = int(((f * N[F].sum(1)).sum(1) < 0).sum())
    info['area_ratio_median'] = round(float(np.median(np.linalg.norm(f, axis=1) /
                                                      np.maximum(np.linalg.norm(f0, axis=1), 1e-15))), 4)
    info['inner'] = int(inner.sum())
    return V, N, info, V0
