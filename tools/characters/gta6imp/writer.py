"""Writer for GTA VI clothing drawables (.zdd, 1.0.2.1): re-serialise the physical block with new
vertex and index buffers, fix every size and pointer field, and emit the three output forms.

Proven offline (see HANDOVER-import.md section 1 / 3):
  - gfx layout: the game's own packer order (size descending, a smaller item fills the space before the
    big-block boundary, 16-byte aligned) - W1 rebuilds all 24 sweatshirt resources byte-identical.
  - fields: vb/ib GfxBuffer dwords + gfx pointer, ib holder counts (meshlets, triangles, remap<<8),
    vertex-declaration slot offsets + tail (nv<<10 | layout bits), blob slot table, page-map block counts.
Guesses are marked GUESS: in the code and listed in the handover with the T-line that settles them.
"""
import os
import struct
import zlib

import numpy as np

from .rsc import Resource, u16, u32, u64, SYS_BASE, GFX_BASE
from . import drawable as D

# blob stream slot -> vertex-declaration slot (proven on 11 geometries, decl offsets == blob offsets)
DECL_SLOT = {0: 0, 2: 4, 11: 9, 19: 11, 6: 16, 7: 17, 8: 20, 9: 21, 1: 24, 12: 25, 13: 26, 3: 28, 4: 29,
             14: 30, 15: 31, 17: 33,
             18: 10}  # slot 18 (fmt 0x27, 4 B): decl[10] == its blob offset on scloweraccsdemon_mr1_003 (W1 sweep 12-11)
DECL_TAIL = 0x138



def align(x, a):
    return (x + a - 1) // a * a


# ------------------------------------------------------------------ layout of the physical block

def pack_layout(sizes, order_hint=None):
    """Offsets for gfx items, the way the game's own packer lays them out (W1 reproduces all 24 sweatshirt
    resources byte for byte with this):
      1. items in size-descending order, each 16-aligned, one after another; T = end (16-aligned);
      2. the memory map cuts the block at B = T & 0xFFFF0000 (big part) and keeps the rest as a tail block,
         so no item may cross B: the first item that would is moved to B, and the space before B is filled
         with the largest later items that fit;
      3. if that move pushes the end past B + 0xFFFF (the tail would itself need a big part), fall back to
         the plain sequential layout padded to a 64 KiB multiple (one big block, no tail).
    Returns (offsets aligned with `sizes`, total bytes)."""
    n = len(sizes)
    # sort key = the 16-ALIGNED size: the game's packer treats 14,204 and 14,208 bytes as equal and keeps their
    # original order (shop fr1_001_loose_cc_long_full+hi; raw-size sorting swapped them and broke W1 there)
    order = sorted(range(n), key=lambda i: (-align(sizes[i], 16), order_hint[i] if order_hint else i))
    seq = [None] * n
    pos = 0
    for i in order:
        seq[i] = align(pos, 16)
        pos = seq[i] + sizes[i]
    T = align(pos, 16)
    B = T & 0xFFFF0000
    crossing = [i for i in order if B and seq[i] < B < seq[i] + sizes[i]]
    if not crossing:
        return seq, T
    offs = [None] * n
    pos = 0
    pending = list(order)
    while pending:
        i = pending[0]
        start = align(pos, 16)
        if start < B < start + sizes[i]:
            for j in list(pending[1:]):
                s2 = align(pos, 16)
                if s2 + sizes[j] <= B:
                    offs[j] = s2
                    pos = s2 + sizes[j]
                    pending.remove(j)
            pos = B
            continue
        offs[i] = start
        pos = start + sizes[i]
        pending.pop(0)
    T2 = align(pos, 16)
    if (T2 & 0xFFFF0000) == B:
        return offs, T2
    return seq, align(T, 0x10000)


def pack_layout_fixed(sizes, total, order_hint=None):
    """Offsets for gfx items inside a physical block of a FIXED size `total` (the original entry's), so the page
    map stays the original's: same big part B = total & 0xFFFF0000 and tail. No item may cross B (the two are
    separate blocks). Items go size-descending; one that would cross B moves to B and the space before B is filled
    with later items that fit (as pack_layout). Returns offsets aligned with `sizes`, or None if they do not fit.
    Used for vicerpf raw archive replacement (route c), which keeps every resource's physical size."""
    n = len(sizes)
    order = sorted(range(n), key=lambda i: (-align(sizes[i], 16), order_hint[i] if order_hint else i))
    B = total & 0xFFFF0000
    offs = [None] * n
    pos = 0
    pending = list(order)
    while pending:
        i = pending[0]
        start = align(pos, 16)
        if B and start < B < start + sizes[i]:
            for j in list(pending[1:]):
                s2 = align(pos, 16)
                if s2 + sizes[j] <= B:
                    offs[j] = s2
                    pos = s2 + sizes[j]
                    pending.remove(j)
            pos = B
            continue
        offs[i] = start
        pos = start + sizes[i]
        pending.pop(0)
    if align(pos, 16) > total:
        return None
    return offs


def block_count(nbytes):
    return int(bool(nbytes & 0x7FFF0000)) + int(bool(nbytes & 0xFFF0))


# ------------------------------------------------------------------ blob (vertex buffer) encoder

def encode_blob(orig_blob, nv, rows, pos_q, base=None, step=None):
    """Build a 0x4042 mesh blob with the original's slot set, slot order and header.
    rows: {slot: bytes (nv * bytes-per-vertex)} for every non-position slot of the original.
    pos_q: '<u8' position words (nv). base/step: quantiser (default: the original's, shared by the drawable)."""
    h = D.parse_blob_header(orig_blob)
    secs = sorted(h['sections'], key=lambda s: s[1])  # by original offset: stream order in the blob
    out = bytearray(orig_blob[:0x80])
    # clear the slot table entries we rewrite
    pos = 0x80
    data = []
    for slot, off, fmt in secs:
        if slot == 0:
            b = np.asarray(pos_q, dtype='<u8').tobytes()
        else:
            b = rows[slot]
        bpv = 8 if slot == 0 else D.FMT_SIZE[fmt]
        assert len(b) == bpv * nv, (slot, len(b), bpv, nv)
        assert pos % 2 == 0 and (pos // 2) < (1 << 24)
        struct.pack_into('<I', out, slot * 4, ((pos // 2) << 8) | fmt)
        data.append(b)
        pos += len(b)
    if base is not None:
        struct.pack_into('<3f', out, 0x60, *base)
    if step is not None:
        struct.pack_into('<3f', out, 0x70, *step)
    return bytes(out) + b''.join(data)


def blob_offsets(blob):
    h = D.parse_blob_header(blob)
    return {s: o for s, o, f in h['sections']}


# ------------------------------------------------------------------ meshlet index buffer encoder

def culling(points, whole):
    """What the game asks before it draws a group of triangles: (radius as f16, c, d) of its descriptor.

    The group's sphere: the centre lies in a cell of 1/16 m, c bits 0-11 = X, 12-23 = Y, d bits 0-11 = Z (each + 2048),
    the centre is the middle of the cell. d bits 14-31 say which way the group faces; 0 = every way, as in the game's own
    groups that do. Found by VicePeds (MIT, see NOTICE-vicepeds.md); it holds for all 563 groups of the reference files.
    Up to 0.41.2 centre and facing were copied from the nearest group of the carrier: shoes lay outside their own sphere,
    and a sleeve could be told it faces forward. The radius holds the `whole` mesh, so nothing is dropped too early."""
    cell = np.clip(np.floor((points.min(0) + points.max(0)) * 8), -2048, 2047).astype(int)
    need = max(float(np.linalg.norm(points - (cell + .5) / 16, axis=1).max()), whole)
    radius = np.float16(min(need, 60000.))
    if float(radius) < need < 60000:
        radius = np.nextafter(radius, np.float16(np.inf))
    x, y, z = (int(v) + 2048 for v in cell)
    return int(radius.view('<u2')), x | y << 12, z


def build_ib(orig_ib, tris, pos):
    """Meshlet index buffer for triangles `tris` (Nx3, new vertex numbers) over positions `pos` (model space).

    Proven: header {u16 n, u16 flags (kept), u32 ntri, u32 nremap}, 16-byte descriptors
    {u32 a, u16 remap start, u16 tri start, u32 c, u32 d}, u32 per triangle (3 x 7-bit local + meshlet << 21),
    u16 remap; buffer = align16(end); <= 128 vertices and <= 128 triangles per meshlet (original max).
    a = {bits 0-6 vertex count-1, bits 7-13 triangle count-1, bits 16-31 f16 radius}; c and d: see culling()."""
    meshlets, words, remap = D.build_meshlets(tris, max_verts=128, max_tris=128)
    pos = np.asarray(pos, float)
    whole = float(np.linalg.norm(pos.max(0) - pos.min(0))) if len(pos) else 1.0
    desc = []
    for (tri_start, ntri, remap_start, vlist) in meshlets:
        radius, c, d = culling(pos[np.array(vlist)], whole)
        a = radius << 16 | ((ntri - 1) & 0x7F) << 7 | ((len(vlist) - 1) & 0x7F)
        # GUESS (review #4): remap/tri starts past 65,535 wrap (u16) - SixNG's decoder reads them that way, but no
        # original sample has a geometry that big, so the game's handling of a wrap is untested.
        desc.append((a, remap_start & 0xFFFF, tri_start & 0xFFFF, c, d))
    n = len(desc)
    if n >= 1 << 16:
        raise ValueError('too many meshlets')
    out = bytearray(struct.pack('<HHII', n, u16(orig_ib, 2), len(words), len(remap)))
    for d in desc:
        out += struct.pack('<IHHII', *d)
    out += words.tobytes() + remap.tobytes()
    end = len(out)
    out += b'\0' * (align(end, 16) - end)
    return bytes(out), dict(n=n, ntri=len(words), nremap=len(remap), end=end)


# ------------------------------------------------------------------ the drawable model

class Drawable:
    """A decoded .zdd with its buffers and geometries, ready to edit."""

    def __init__(self, data, virtual_size, name=''):
        self.r = Resource.from_decoded(data, virtual_size, name)
        self.name = name
        self.bufs = D.find_buffers(self.r)
        self.geos = D.find_geometries(self.r, self.bufs)
        self.new = {}  # buffer index -> new bytes
        self.ibinfo = {}  # ib buffer index -> dict(n, ntri, nremap)
        self.nv = {}  # vb buffer index -> new vertex count
        self.newpos = {}  # geometry index -> new model-space positions (for the bounds update)

    @classmethod
    def load(cls, path, virtual_size, name=None):
        with open(path, 'rb') as f:
            return cls(f.read(), virtual_size, name or os.path.basename(path).rsplit('.', 1)[0])

    def buf_bytes(self, i):
        b = self.bufs[i]
        return bytes(self.r.gfx[b.gfx_off: b.gfx_off + b.bytes])

    def geometry(self, gi):
        g = self.geos[gi]
        return D.decode_geometry(self.buf_bytes(g['vb']), self.buf_bytes(g['ib']))

    # -- edits
    def set_geometry(self, gi, blob, ib, ibinfo, nv, pos=None):
        g = self.geos[gi]
        self.new[g['vb']] = blob
        self.new[g['ib']] = ib
        self.ibinfo[g['ib']] = ibinfo
        self.nv[g['vb']] = nv
        if pos is not None:
            self.newpos[gi] = np.asarray(pos, dtype=np.float64)

    def write(self, phys_size=None):
        """Serialise: returns (decoded bytes, virtual size, physical size).
        phys_size: lay the physical block out at exactly this size (the original's, zero-padded; route c archive
        replacement keeps it); raises ValueError when the new buffers do not fit. Default: the game packer's layout."""
        r = self.r
        sys_ = bytearray(r.sys)
        items = sorted(range(len(self.bufs)), key=lambda i: self.bufs[i].gfx_off)
        data = {i: self.new.get(i, self.buf_bytes(i)) for i in items}
        sizes = [len(data[i]) for i in items]
        pm = r.sys_off(u64(sys_, 8))
        orig_np = sys_[pm + 9]
        if phys_size is not None:
            offs = pack_layout_fixed(sizes, phys_size, order_hint=[self.bufs[i].gfx_off for i in items])
            if offs is None:
                raise ValueError('%s: new buffers (%d bytes) do not fit the original physical block (%d bytes)'
                                 % (self.name, sum(align(x, 16) for x in sizes), phys_size))
            total = phys_size
        else:
            offs, total = pack_layout(sizes, order_hint=[self.bufs[i].gfx_off for i in items])
            # keep the page-map physical block count <= the original (the map has room for that many entries)
            if block_count(total) > orig_np:
                total = align(total, 0x10000)  # one big block
        np_ = block_count(total)
        sys_[pm + 9] = np_
        gfx = bytearray(total)
        for i, o in zip(items, offs):
            gfx[o: o + len(data[i])] = data[i]
            st = self.bufs[i].struct_off
            struct.pack_into('<I', sys_, st + 0x08, len(data[i]) // 4)
            struct.pack_into('<Q', sys_, st + 0x18, GFX_BASE + o)
        for gi, g in enumerate(self.geos):
            vb, ib = g['vb'], g['ib']
            if vb in self.nv:
                nv = self.nv[vb]
                offsets = blob_offsets(data[vb])
                decl = r.sys_off(u64(sys_, self.bufs[vb].struct_off + 0x40))
                for s, o in offsets.items():
                    struct.pack_into('<I', sys_, decl + 4 * DECL_SLOT[s], o)
                tail = u32(sys_, decl + DECL_TAIL)
                struct.pack_into('<I', sys_, decl + DECL_TAIL, (nv << 10) | (tail & 0x3FF))
            if ib in self.ibinfo:
                info = self.ibinfo[ib]
                h = g['holder']
                if info['ntri'] > 0xFFFF or info['n'] > 0xFFFF:  # review #4: the holder fields are u16; never truncate
                    raise ValueError('geometry has %d triangles / %d meshlets: the holder stores u16 counts (split the mesh)'
                                     % (info['ntri'], info['n']))
                struct.pack_into('<HHI', sys_, h + 0x08, info['n'], info['ntri'], info['nremap'] << 8)
        if self.newpos:
            old = []
            for gi in range(len(self.geos)):
                P = self.geometry(gi)['pos'].astype(np.float64)
                old.append((P.min(0), P.max(0)))
            new = {gi: (P.min(0), P.max(0)) for gi, P in self.newpos.items()}
            self.bounds_log = update_bounds(sys_, old, new)
            write_tilted(sys_, self.geos, new)
        return bytes(sys_) + bytes(gfx), len(sys_), total


def tilted_boxes(sys_, geos):
    """Geometry index -> where its tilted box lies: {low x,y,z,0; high x,y,z,0; three axes x,y,z,0}, 0x50 bytes.

    The drawable's extension (+0xB0) points at them (+0x40) and holds their number (u16 +0x48), in the order of the
    levels and their models. A corner is the least or greatest of axis . point; checked on the garment carrier and the
    player's body files (within 0.01 mm). From about 15 m on the game draws a mesh squeezed into its box, so a box
    left over from the carrier folds up arms, skirts and whole characters. Layout and the effect in game: VicePeds
    (MIT, see NOTICE-vicepeds.md)."""
    end = len(sys_)

    def at(o):
        if o is None or o + 8 > end:
            return None
        p = u64(sys_, o) - 0x50000000
        return p if 0 < p < end else None
    root = at(at(0x30))
    ext = at(None if root is None else root + 0xB0)
    first = at(None if ext is None else ext + 0x40)
    if first is None or ext + 0x4A > end:
        return {}
    many = u16(sys_, ext + 0x48)
    if first + many * 0x50 > end:
        return {}
    known = {g['record'] - 8: i for i, g in enumerate(geos)}
    out, k = {}, 0
    for lod in range(0x50, 0x70, 8):
        level = at(root + lod)
        models = at(level)
        for i in range(u16(sys_, level + 8) if models is not None else 0):
            model = at(models + 8 * i)
            table = at(None if model is None else model + 8)
            if table is None:
                return {}
            for j in range(u16(sys_, model + 0x10)):
                g = at(table + 8 * j)
                if g not in known:
                    return {}
                out[known[g]] = first + 0x50 * k
                k += 1
    return out if k == many else {}


def write_tilted(sys_, geos, new):
    """The boxes of the changed geometries, along the plain axes."""
    where = tilted_boxes(sys_, geos)
    for gi, (lo, hi) in new.items():
        if gi in where:
            struct.pack_into('<20f', sys_, where[gi], *lo, 0, *hi, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0)


def update_bounds(sys_, old, new, tol=2e-4):
    """Grow the axis-aligned boxes in the virtual block that cover changed geometries.

    Proven layout (tools/bounds_probe.py, 24 resources): an array of 32-byte boxes {min x,y,z, w=min.x,
    max x,y,z, w=max.x}, one per geometry of a model plus the model's (and the drawable's) whole box; every
    stored box equals the union of the decoded boxes of the geometries inside it (within 2e-4).
    GUESS (use): the game culls with these boxes; a box that is too small would make the piece vanish at the
    screen edge. So every box whose geometry set contains a changed geometry is only ever grown (never
    shrunk) to cover the new positions; files without position changes stay byte-identical.
    old: [(lo, hi)] per geometry (decoded originals); new: {gi: (lo, hi)} for changed geometries.
    Returns a list of (offset, old 8 floats, new 8 floats)."""
    log = []
    n = len(sys_) - 31
    for o in range(0, n, 16):
        with np.errstate(invalid='ignore', over='ignore'):
            v = np.frombuffer(bytes(sys_[o:o + 32]), '<f4').astype(np.float64)
        if not (v[3] == v[0] and v[7] == v[4]) or not np.isfinite(v).all():
            continue
        lo, hi = v[0:3], v[4:7]
        if not (lo < hi).all():
            continue
        S = [g for g, (a, b) in enumerate(old) if (a >= lo - tol).all() and (b <= hi + tol).all()]
        if not S:
            continue
        ulo = np.min([old[g][0] for g in S], 0)
        uhi = np.max([old[g][1] for g in S], 0)
        if not ((np.abs(ulo - lo) < tol).all() and (np.abs(uhi - hi) < tol).all()):
            continue
        ch = [g for g in S if g in new]
        if not ch:
            continue
        nlo = np.minimum(lo, np.min([new[g][0] for g in ch], 0))
        nhi = np.maximum(hi, np.max([new[g][1] for g in ch], 0))
        if (nlo == lo).all() and (nhi == hi).all():
            continue
        nv = np.array([*nlo, nlo[0], *nhi, nhi[0]], dtype='<f4')
        struct.pack_into('<8f', sys_, o, *nv)
        log.append((o, v.tolist(), nv.tolist()))
    # Drawable record (review 18:50, 51/51 files): 48 bytes {sphere cx, cy, cz, r; box min x,y,z, 0; box max x,y,z, 0}
    # covering the union of ALL geometries shifted by +1.0 in z. GUESS (use): culling/LOD of the whole drawable.
    # Grown (never shrunk) to the new union; sphere = box centre, radius >= half diagonal.
    if new:
        alo = np.min([new[g][0] if g in new else old[g][0] for g in range(len(old))], 0)
        ahi = np.max([new[g][1] if g in new else old[g][1] for g in range(len(old))], 0)
        olo = np.min([b[0] for b in old], 0); ohi = np.max([b[1] for b in old], 0)
        for o in range(0, len(sys_) - 47, 16):
            with np.errstate(invalid='ignore', over='ignore'):
                f = np.frombuffer(bytes(sys_[o:o + 48]), '<f4').astype(np.float64)
            if not np.isfinite(f).all() or f[7] != 0 or f[11] != 0 or f[3] <= 0:
                continue
            for dz in (1.0, 0.0):
                sh = np.array([0, 0, dz])
                if (np.abs(f[4:7] - (olo + sh)) < 1e-3).all() and (np.abs(f[8:11] - (ohi + sh)) < 1e-3).all():
                    nlo = np.minimum(f[4:7], alo + sh); nhi = np.maximum(f[8:11], ahi + sh)
                    if (nlo == f[4:7]).all() and (nhi == f[8:11]).all():
                        break
                    cen = (nlo + nhi) / 2
                    r = max(float(f[3]), float(np.linalg.norm(nhi - nlo)) / 2)
                    nf = np.array([*cen, r, *nlo, 0, *nhi, 0], dtype='<f4')
                    if not np.array_equal(nf.astype(np.float64), f):
                        struct.pack_into('<12f', sys_, o, *nf)
                        log.append((o, f.tolist(), nf.tolist()))
                    break
    return log


# ------------------------------------------------------------------ output forms

def loc_words(virtual, physical, vflags=0xB, pflags=0x1, bit31=0):
    """Resource location size words for a .zdd (proven from metapeds_player.rpf's TOC: every type-4 row has
    u32[0] low nibble 0xB, bit 31 clear, u32[1] low nibble 0x1)."""
    assert virtual % 16 == 0 and physical % 16 == 0
    return (virtual | vflags | (bit31 << 31)), (physical | pflags)


def rsc8_header(virtual, physical, compressed=False):
    """16-byte RSC8 header of a loose resource file.
    Proven from the exe: 0x1428CED60 builds exactly this header for archive entries
    ('RSC8', 0x1F00 | (w0 & 0xF) << 4 | (w1 & 0xF), w0, w1) - checked against 31 embedded RSC8 resources in
    two AWC banks (0x1F41, w0 low 4, w1 low 1); RawStreamer (0x1428C6A60) reads 16 bytes, checks the magic,
    takes the size from w0/w1 (0x142A899F0); slot 0x2F8 (0x141FBF1C0) = ((ver >> 8) + 1) & 0x1F is the deflate
    flag, so 0x1F means stored raw. GUESS (T-I1 settles): raw sys+gfx follow the header directly.
    compressed=True is the switch-off variant (version bits 8-12 = 0 -> deflate flag 1, one raw deflate
    stream), used only if the raw form fails."""
    w0, w1 = loc_words(virtual, physical)
    hi = 0x00 if compressed else 0x1F
    ver = (hi << 8) | ((w0 & 0xF) << 4) | (w1 & 0xF)
    return b'RSC8' + struct.pack('<III', ver, w0, w1)


def loose_file(decoded, virtual, compressed=False):
    physical = len(decoded) - virtual
    body = decoded
    if compressed:
        c = zlib.compressobj(9, zlib.DEFLATED, -15)
        body = c.compress(decoded) + c.flush()
    return rsc8_header(virtual, physical, compressed) + body


# vicerpf chunked stored form (write.rs): lead 16 zero bytes, chunks per map block, zlib (codec 3) when smaller
def block_chunks(nbytes, cap=32 << 20):
    out = []
    big = nbytes & 0x7FFF0000
    while big > cap:
        out.append(cap)
        big -= cap
    if big:
        out.append(big)
    if nbytes & 0xFFF0:
        out.append(nbytes & 0xFFF0)
    return out


def stored_form(decoded, virtual, level=9):
    """Stored archive bytes + chunk list [(size, stored, codec)] the way vicerpf's write.rs stores a resource
    (chunk table format 2). Used only to compare with the original .stored; the archive itself is written by
    vicerpf mod pack."""
    phys = len(decoded) - virtual
    out = bytearray(16)
    chunks = []
    at = 0
    for n in block_chunks(virtual) + block_chunks(phys):
        piece = decoded[at: at + n]
        z = zlib.compress(piece, level)
        codec, b = (3, z) if len(z) < n else (0, piece)
        chunks.append((n, len(b), codec))
        out += b + b'\0' * ((-len(b)) & 15)
        at += n
    return bytes(out), chunks


# ------------------------------------------------------------------ helpers for the W steps

def fields_to_q(fields):
    """Position fields (24/24/16-bit ints, slot order) -> '<u8' words (exact inverse of decode_positions)."""
    f = np.asarray(fields, dtype=np.uint64)
    x, y, z = f[:, 0], f[:, 1], f[:, 2]
    return ((x & 0xFF) | ((y & 0xFF) << 8) | ((x >> 8) << 16) | ((y >> 8) << 32) | (z << 48)).astype('<u8')


def serialise_ib(m, pad_to=None):
    """Re-serialise a parsed meshlet buffer (parse_meshlets dict) unchanged."""
    out = bytearray(struct.pack('<HHII', m['n'], m['unk2'], m['ntri'], m['nremap']))
    for d in m['desc']:
        out += struct.pack('<IHHII', *d)
    out += np.asarray(m['tris'], dtype='<u4').tobytes() + np.asarray(m['remap'], dtype='<u2').tobytes()
    end = len(out)
    out += b'\0' * ((pad_to or align(end, 16)) - end)
    return bytes(out), dict(n=m['n'], ntri=m['ntri'], nremap=m['nremap'], end=end)


def rows_of(G, keep=None):
    """Per-slot raw rows of a decoded geometry (optionally only the vertex numbers in `keep`)."""
    nv = G['nv']
    out = {}
    for s, (fmt, b) in G['raw'].items():
        bpv = D.FMT_SIZE[fmt]
        a = np.frombuffer(b, dtype='u1').reshape(nv, bpv)
        out[s] = (a[keep] if keep is not None else a).tobytes()
    return out


def count_flipped(G):
    """Triangles whose face normal points against the sum of their stored vertex normals (SixNG decode_mesh
    calls these 'flipped' and turns them round; the original sweatshirt has 122 in 130,525)."""
    P = G['pos'].astype(np.float64)
    T = G['tris']
    if 'normal' not in G or not len(T):
        return 0
    f = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    N = np.where(np.asarray(G['normal_valid'])[:, None], G['normal'], 0.0)  # SixNG: bit 31 clear = no normal
    n = N[T].sum(1)
    return int(((f * n).sum(1) < 0).sum())


def rebuild_identity(dr, gi):
    """W1 for one geometry: decode every stream and write it back through the encoders."""
    G = dr.geometry(gi)
    g = dr.geos[gi]
    orig_blob = dr.buf_bytes(g['vb'])
    blob = encode_blob(orig_blob, G['nv'], rows_of(G), fields_to_q(G['pos_fields']))
    ib, info = serialise_ib(G['meshlets'])
    dr.set_geometry(gi, blob, ib, info, G['nv'])
