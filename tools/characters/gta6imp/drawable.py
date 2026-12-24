"""Mesh blob (0x4042) + meshlet index buffer codec for GTA VI drawables.

Layouts follow SixNG drawable.rs (reader, 0.44.x) and are re-proven in
HANDOVER-import.md section 1 by decoding the sweatshirt and matching SixNG's glb.
"""
import struct
import numpy as np
from .rsc import u16, u32, u64, f32

UV_SLOTS = (3, 4, 14, 15)
STREAM_NAMES = {0: 'position', 1: 'colour0', 2: 'normal', 3: 'uv0', 4: 'uv1', 6: 'weights0',
                7: 'weights1', 8: 'joints0', 9: 'joints1', 11: 'tangent', 12: 'colour1',
                13: 'regions', 14: 'uv2', 15: 'uv3'}
# bytes per vertex per format code (for the formats seen on peds)
FMT_SIZE = {0x21: 4, 0x26: 4, 0x27: 4, 0x28: 4, 0x42: 8, 0x8C: 16, 0x25: 4, 0x4A: 8, 0x4B: 8, 0x84: 16}


class GfxBuffer:
    def __init__(self, struct_off, gfx_off, nbytes, flags, kind):
        self.struct_off, self.gfx_off, self.bytes, self.flags, self.kind = struct_off, gfx_off, nbytes, flags, kind
        self.blob = None

    def __repr__(self):
        return f'GfxBuffer(struct={self.struct_off:#x} gfx={self.gfx_off:#x} bytes={self.bytes} kind={self.kind} flags={self.flags:#x} blob={self.blob is not None})'


def parse_blob_header(b):
    if len(b) < 0x80 or u32(b, 0) != 0x4042:
        return None
    sections = []
    for slot in range(23):
        v = u32(b, slot * 4)
        if v and slot * 4 < 0x5C:
            sections.append((slot, (v >> 8) * 2, v & 0xFF))
    offs = [s[1] for s in sections if s[1] > 0x80 and s[1] <= len(b)]
    nv = (min(offs) - 0x80) // 8 if offs else 0
    return dict(sections=sections, base=struct.unpack_from('<3f', b, 0x60), mode=u32(b, 0x6C),
                step=struct.unpack_from('<3f', b, 0x70), w=f32(b, 0x7C), unk5c=u32(b, 0x5C), nv=nv)


def find_buffers(r):
    out = []
    p = 0
    sys = r.sys
    while p + 0x20 <= len(sys):
        ptr = u64(sys, p + 0x18)
        k = u16(sys, p + 0x0E)
        if ptr >> 28 == 6 and u16(sys, p + 0x0C) == 4 and k in (8, 9):
            go = r.gfx_off(ptr)
            if go is not None:
                nb = u32(sys, p + 8) * 4
                gb = GfxBuffer(p, go, nb, u32(sys, p + 0x10), k)
                gb.blob = parse_blob_header(bytes(r.gfx[go:min(go + nb, len(r.gfx))]))
                out.append(gb)
                p += 0x20
                continue
        p += 8
    return out


def find_geometries(r, bufs):
    by_struct = {b.struct_off: i for i, b in enumerate(bufs)}

    def target(ptr):
        o = r.sys_off(ptr)
        return by_struct.get(o) if o is not None else None
    out = {}
    o = 0
    while o + 0x40 <= len(r.sys):
        vb = target(u64(r.sys, o))
        if vb is not None and bufs[vb].blob is not None:
            holder = r.sys_off(u64(r.sys, o + 0x38))
            if holder is not None:
                ib = target(u64(r.sys, holder))
                if ib is not None and bufs[ib].blob is None and vb not in out:
                    out[vb] = dict(vb=vb, ib=ib, record=o, holder=holder)
        o += 8
    return [out[k] for k in sorted(out)]


# ---------------------------------------------------------------- positions

def decode_positions(blob, h):
    n = h['nv']
    q = np.frombuffer(blob, dtype='<u8', count=n, offset=0x80)
    x = (((q >> 16) & 0xFFFF) << 8) | (q & 0xFF)
    y = (((q >> 32) & 0xFFFF) << 8) | ((q >> 8) & 0xFF)
    z = q >> 48
    raw = np.stack([x, y, z], 1).astype(np.float64)
    p = raw * np.array(h['step'], dtype=np.float32) + np.array(h['base'], dtype=np.float32)
    return p.astype(np.float32), raw.astype(np.int64)


AXIS_ORDERS = {2: (0, 1, 2), 1: (2, 0, 1), 0: (2, 1, 0)}


def slots_to_model(p, mode):
    """Quantiser slots -> model (RAGE Z-up) axes. order[k] = model axis held in slot k."""
    o = AXIS_ORDERS.get(mode, (0, 1, 2))
    m = np.empty_like(p)
    for k in range(3):
        m[:, o[k]] = p[:, k]
    return m


def model_to_slots(m, mode):
    o = AXIS_ORDERS.get(mode, (0, 1, 2))
    return np.stack([m[:, o[k]] for k in range(3)], 1)


def encode_positions(slots_xyz, base, step):
    """Inverse of decode_positions: 24/24/16-bit fields, value = field*step + base."""
    base = np.array(base, dtype=np.float64)
    step = np.array(step, dtype=np.float64)
    f = np.rint((slots_xyz.astype(np.float64) - base) / step)
    lim = np.array([(1 << 24) - 1, (1 << 24) - 1, (1 << 16) - 1])
    if (f < 0).any() or (f > lim).any():
        raise ValueError('position outside the quantiser range; re-fit base/step')
    f = f.astype(np.uint64)
    x, y, z = f[:, 0], f[:, 1], f[:, 2]
    q = (x & 0xFF) | ((y & 0xFF) << 8) | ((x >> 8) << 16) | ((y >> 8) << 32) | (z << 48)
    return q.astype('<u8')


def fit_quantiser(slots_xyz):
    """Pick base/step so the 24/24/16-bit fields cover the box. GUESS: the game's
    encoder uses base = box min and step = extent / (2^bits - 1); the original
    sweatshirt header is compared against this in the tests (only the field
    values matter to the decoder, so any base/step that decodes right is valid)."""
    lo = slots_xyz.min(0).astype(np.float64)
    hi = slots_xyz.max(0).astype(np.float64)
    ext = np.maximum(hi - lo, 1e-6)
    step = ext / np.array([(1 << 24) - 1, (1 << 24) - 1, (1 << 16) - 1])
    step = step.astype(np.float32).astype(np.float64)
    # make sure max fits after float32 rounding
    step = np.nextafter(step.astype(np.float32), np.float32(np.inf)).astype(np.float64)
    base, step32 = lo.astype(np.float32), step.astype(np.float32)
    lim = np.array([(1 << 24) - 1, (1 << 24) - 1, (1 << 16) - 1])
    f = np.rint((slots_xyz.astype(np.float64) - base.astype(np.float64)) / step32.astype(np.float64))
    if (f >= 0).all() and (f <= lim).all():
        return base, step32  # every box that fitted before 12-11 20:00 keeps the very same base/step (outputs unchanged)
    # 12-11 2xs6: float32 rounding put base above the lowest point by more than one step (tiny extents, e.g. the knee
    # patch feet_mr1_000_pantsrip_a00: ulp 6e-8 > step 2e-8): base one float32 ulp down, the step covers the top from it
    base = np.where(base.astype(np.float64) > lo, np.nextafter(base, np.float32(-np.inf)), base).astype(np.float32)
    ext = np.maximum(hi - base.astype(np.float64), 1e-6)
    step = (ext / lim).astype(np.float32)
    step = np.nextafter(step, np.float32(np.inf))
    return base, step.astype(np.float32)


# ---------------------------------------------------------------- normals / tangents

def octa_decode(w):
    w = np.asarray(w, dtype=np.uint32)
    x = (w & 1023).astype(np.float32) / 1023 * 2 - 1
    y = ((w >> 10) & 1023).astype(np.float32) / 1023 * 2 - 1
    z = 1 - np.abs(x) - np.abs(y)
    t = np.maximum(-z, 0)
    x = x + np.where(x >= 0, -t, t)
    y = y + np.where(y >= 0, -t, t)
    n = np.stack([x, y, z], 1)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12), (w >> 31) == 1


def octa_encode(n, keep_hi=None):
    """Unit normals -> stream-2 words (fmt 0x21): octahedral x bits 0-9, y bits 10-19, bit 31 set.
    keep_hi: optional original words whose bits 20-30 are copied (GUESS: unknown, zero on most)."""
    n = np.asarray(n, dtype=np.float64)
    n = n / np.maximum(np.abs(n).sum(1, keepdims=True), 1e-12)
    x, y, z = n[:, 0].copy(), n[:, 1].copy(), n[:, 2]
    neg = z < 0
    ox = np.where(neg, (1 - np.abs(y)) * np.where(x >= 0, 1, -1), x)
    oy = np.where(neg, (1 - np.abs(x)) * np.where(y >= 0, 1, -1), y)
    qx = np.clip(np.rint((ox + 1) / 2 * 1023), 0, 1023).astype(np.uint32)
    qy = np.clip(np.rint((oy + 1) / 2 * 1023), 0, 1023).astype(np.uint32)
    w = qx | (qy << 10) | np.uint32(1 << 31)
    if keep_hi is not None:
        w |= np.asarray(keep_hi, dtype=np.uint32) & np.uint32(0x7FF00000)
    return w.astype('<u4')


def tangent_decode_raw(w):
    w = np.asarray(w, dtype=np.uint32)
    t = np.stack([((w >> s) & 1023).astype(np.float32) / 1023 * 2 - 1 for s in (0, 10, 20)], 1)
    sign = np.where((w >> 31) & 1 == 1, -1.0, 1.0).astype(np.float32)
    return t, sign, (w >> 30) & 3


def tangent_encode(t, sign):
    """Tangent xyz + handedness -> stream-11 word (fmt 0x27 R10G10B10A2). A2 = 3 when w = -1 (as stored), else 0.
    GUESS: A2 = 0 for w=+1 (SixNG only reads bit 31); the original's A2 values are histogrammed in the tests."""
    t = np.asarray(t, dtype=np.float64)
    q = np.clip(np.rint((t + 1) / 2 * 1023), 0, 1023).astype(np.uint32)
    a = np.where(np.asarray(sign) < 0, 3, 0).astype(np.uint32)
    return (q[:, 0] | (q[:, 1] << 10) | (q[:, 2] << 20) | (a << 30)).astype('<u4')


# ---------------------------------------------------------------- meshlets

def parse_meshlets(ib):
    n = u16(ib, 0)
    ntri = u32(ib, 4)
    nremap = u32(ib, 8)
    desc = [struct.unpack_from('<IHHII', ib, 0x0C + 16 * k) for k in range(n)]
    tri0 = 0x0C + 16 * n
    tris = np.frombuffer(ib, dtype='<u4', count=ntri, offset=tri0)
    rem0 = tri0 + 4 * ntri
    remap = np.frombuffer(ib, dtype='<u2', count=nremap, offset=rem0)
    return dict(n=n, unk2=u16(ib, 2), ntri=ntri, nremap=nremap, desc=desc, tris=tris, remap=remap,
                end=rem0 + 2 * nremap)


def decode_meshlets(ib, nv):
    m = parse_meshlets(ib)
    starts = []
    wrap = 0
    prev = 0
    for d in m['desc']:
        s = d[1]
        if s < prev:
            wrap += 0x10000
        prev = s
        starts.append(s + wrap)
    starts = np.array(starts, dtype=np.int64)
    w = m['tris'].astype(np.int64)
    ml = w >> 21
    base = starts[ml]
    loc = np.stack([(w >> s) & 0x7F for s in (0, 7, 14)], 1)
    idx = m['remap'].astype(np.int64)[base[:, None] + loc]
    return idx, m


def build_meshlets(tris, max_verts=128, max_tris=None, descriptor_fn=None):
    """Greedy meshlet builder: triangles in the given order, a new meshlet when the local
    vertex set would exceed max_verts (7-bit local index) or max_tris.
    Returns (bytes, info). Descriptor layout: u32 a, u16 remap_start (wraps), u16 tri_start, u32 c, u32 d.
    GUESS: a/c/d (unknown, maybe counts/cull data) come from descriptor_fn(meshlet) (see writer)."""
    tris = np.asarray(tris, dtype=np.int64)
    if max_tris is None:
        max_tris = 1 << 21  # tri start is u16, but triangle words carry the meshlet number from bit 21
    meshlets = []  # (tri_start, tri_count, remap_list)
    words = []
    cur_map, cur_list, cur_start, cur_ntri = {}, [], 0, 0
    remap = []

    def flush():
        nonlocal cur_map, cur_list, cur_start, cur_ntri
        if cur_ntri:
            meshlets.append((cur_start, cur_ntri, len(remap), list(cur_list)))
            remap.extend(cur_list)
        cur_map, cur_list, cur_ntri = {}, [], 0
        cur_start = len(words)

    for t in tris:
        new = [v for v in dict.fromkeys(t.tolist()) if v not in cur_map]
        if len(cur_list) + len(new) > max_verts or cur_ntri >= max_tris:
            flush()
            new = list(dict.fromkeys(t.tolist()))
        for v in new:
            cur_map[v] = len(cur_list)
            cur_list.append(v)
        mlno = len(meshlets)
        if mlno >= (1 << 11):
            raise ValueError('more than 2048 meshlets: meshlet number (0..2047) does not fit bits 21-31')
        a, b, c = (cur_map[int(v)] for v in t)
        words.append(a | (b << 7) | (c << 14) | (mlno << 21))
        cur_ntri += 1
    flush()
    return meshlets, np.array(words, dtype='<u4'), np.array(remap, dtype='<u2')


# ---------------------------------------------------------------- whole geometry

def stream_view(blob, h, slot, nbytes_per_vertex=None):
    for s, off, fmt in h['sections']:
        if s == slot:
            bpv = nbytes_per_vertex or FMT_SIZE.get(fmt)
            if bpv is None:
                return None, fmt
            return blob[off: off + bpv * h['nv']], fmt
    return None, None


def decode_geometry(blob, ibb, h=None):
    """Decode every stream of one geometry (RAGE model space, Z-up). Raw words kept for re-encoding."""
    h = h or parse_blob_header(blob)
    nv = h['nv']
    g = dict(nv=nv, header=h)
    slots_p, raw = decode_positions(blob, h)
    g['pos_slots'] = slots_p
    g['pos_fields'] = raw
    g['pos'] = slots_to_model(slots_p, h['mode'])
    raw_streams = {}
    for s, off, fmt in h['sections']:
        if s == 0:
            continue
        bpv = FMT_SIZE.get(fmt)
        raw_streams[s] = (fmt, bytes(blob[off: off + bpv * nv]))
    g['raw'] = raw_streams

    def words(slot, dt='<u4', per=1):
        f, b = raw_streams.get(slot, (None, None))
        if b is None:
            return None
        return np.frombuffer(b, dtype=dt).reshape(nv, per) if per > 1 else np.frombuffer(b, dtype=dt)
    nw = words(2)
    if nw is not None:
        g['normal'], g['normal_valid'] = octa_decode(nw)
    tw = words(11)
    if tw is not None:
        g['tangent'], g['tangent_sign'], g['tangent_a2'] = tangent_decode_raw(tw)
    w19 = words(19)
    if w19 is not None:
        g['slot19'] = tangent_decode_raw(w19)
    for k, s in enumerate(UV_SLOTS):
        f, b = raw_streams.get(s, (None, None))
        if b is None:
            continue
        if f == 0x28:
            g[f'uv{k}'] = np.frombuffer(b, dtype='<i2').reshape(nv, 2).astype(np.float32) / 8192
        elif f == 0x42:
            g[f'uv{k}'] = np.frombuffer(b, dtype='<f4').reshape(nv, 2)
    for name, s in (('colour0', 1), ('colour1', 12), ('regions', 13), ('weights0', 6), ('weights1', 7)):
        f, b = raw_streams.get(s, (None, None))
        if b is not None:
            g[name] = np.frombuffer(b, dtype='u1').reshape(nv, 4)
    for name, s in (('joints0', 8), ('joints1', 9)):
        f, b = raw_streams.get(s, (None, None))
        if b is not None and f == 0x8C:
            w = np.frombuffer(b, dtype='<u4').reshape(nv, 4)
            g[name + '_words'] = w
            g[name] = (w & 0x0FFF).astype(np.int64)
    idx, m = decode_meshlets(ibb, nv)
    g['tris'] = idx
    g['meshlets'] = m
    return g
