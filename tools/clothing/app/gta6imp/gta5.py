"""GTA V PC add-on clothes as an INPUT format (12-11, worker 2xs6): .ydd / .ydr / .yft (+ .ytd textures) -> a model
dict for convert.py (same shape as load_model: V/F/N/UV in glTF space, meta).

Own code. Format facts only: CodeWalker's public layouts as summarised in the GPL-3.0 project bilelky/vicesouls
(tools/rsc7.py; read for the offsets, no code copied) and RAGE notes. Every file is DATA: nothing in it is run, every
offset is bounds-checked, and a broken file raises ValueError.

  RSC7 resource: 16-byte header {magic 'RSC7', version, system flags, graphics flags}, then ONE raw-deflate stream of
  the system segment followed by the graphics segment. Segment size from the flags: page unit 0x200 << (flags & 0xF),
  page counts in bit fields of 1, 2, 4, 6, 7, 1, 1, 1, 1 bits from bit 4, the i-th field's pages are unit << (8 - i).
  Pointers: 0x5xxxxxxx = system segment offset, 0x6xxxxxxx = graphics segment offset.
  DrawableDictionary: +0x20 hashes ptr, +0x28 count u16, +0x30 drawables ptr, +0x38 count u16.
  Drawable: +0x10 ShaderGroup, +0x18 Skeleton, +0x50 high-detail model list {ptr array, u16 count at +8}.
  Model: +0x08 geometry ptr array, +0x10 count u16, +0x20 shader index per geometry (u16 array).
  Geometry: +0x18 VertexBuffer, +0x38 IndexBuffer, +0x68 bone id ptr, +0x72 bone id count u16.
  VertexBuffer: +0x08 stride u16, +0x10 data ptr (or +0x20), +0x18 vertex count u32, +0x30 declaration ptr.
  Declaration: u32 semantic mask, u16 stride, u64 type nibbles (one per semantic: position, blend weights, blend
  indices, normal, colour0, colour1, texcoord0-7, tangent, binormal).
  IndexBuffer: +0x08 index count u32, +0x10 data ptr, u16 indices.
  ShaderGroup: +0x08 embedded TextureDictionary, +0x10 shader ptr array, +0x18 count u16.
  Shader: +0x00 params ptr, +0x08 name hash, +0x10 param count u8; params = 16-byte entries {u8 type (0 texture,
  n = n vec4s), ptr at +8}, then the vec4 data, then one u32 name hash per param. DiffuseSampler = joaat 0xF1FE2B71.
  TextureDictionary: +0x30 texture ptr array, +0x38 count u16; Texture: +0x28 name ptr, +0x50 width u16, +0x52 height,
  +0x56 stride (bytes per row of the first level), +0x58 format u32, +0x5D levels u8, +0x70 data ptr.
  Fragment (.yft): +0x30 drawable ptr.

GUESS V1: the offsets above are the LEGACY PC layout (FiveM / OpenIV add-on files). No real add-on file was at hand on
  12-11 (none on the PC; licence-clean ones are rare), so this reader is tested only on files tools/test_gta5.py writes
  from the same facts. GTA V Enhanced (Gen9) resources are refused by the magic check. A real file that fails shows
  which pointer broke (ValueError text) -> fix the offset here.
GUESS V2: peds are bound facing -y with the right hand at -x (vicesouls' previews; RAGE, like our GTA VI pieces, G3
  settled 12-11 19:03). front='+y' turns the model round. No 'up' guess: RAGE is Z up.
GUESS V3: Dec3N normals are 10:10:10:2 signed (CodeWalker's type 10); vicesouls reads them as 4 bytes / 127.
Triangle winding is not guessed: it is checked against the stored normals and flipped when most faces disagree.
"""
import struct
import zlib

import numpy as np

DIFFUSE = 0xF1FE2B71
COMPONENTS = ('head', 'berd', 'hair', 'uppr', 'lowr', 'hand', 'feet', 'teef', 'accs', 'task', 'decl', 'jbib')
TORSO_ORDER = ('jbib', 'uppr', 'accs', 'task', 'decl')  # default pick for a torso slot (the sweatshirt host)
SEMANTICS = ('position', 'blendweights', 'blendindices', 'normal', 'colour0', 'colour1') + \
    tuple('texcoord%d' % i for i in range(8)) + ('tangent', 'binormal')
# component type nibble -> (bytes, decoder)
_TYPES = {
    1: (4, lambda a: a.view('<f2').reshape(-1, 2)),
    2: (4, lambda a: a.view('<f4').reshape(-1, 1)),
    3: (8, lambda a: a.view('<f2').reshape(-1, 4)),
    5: (8, lambda a: a.view('<f4').reshape(-1, 2)),
    6: (12, lambda a: a.view('<f4').reshape(-1, 3)),
    7: (16, lambda a: a.view('<f4').reshape(-1, 4)),
    8: (4, lambda a: a.reshape(-1, 4)),
    9: (4, lambda a: a.reshape(-1, 4)),
    10: (4, None),  # Dec3N, decoded below (GUESS V3)
}
TEX_FORMATS = {21: 'A8R8G8B8', 22: 'X8R8G8B8', 32: 'A8B8G8R8', 28: 'A8', 50: 'L8',
               0x31545844: 'DXT1', 0x33545844: 'DXT3', 0x35545844: 'DXT5',
               0x31495441: 'ATI1', 0x32495441: 'ATI2', 0x20374342: 'BC7'}


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


KNOWN = {joaat('%s_%03d_%s' % (c, i, s)): '%s_%03d_%s' % (c, i, s) for c in COMPONENTS for i in range(64) for s in 'ur'}


def pages(flags):
    unit = 0x200 << (flags & 0xF)
    total, bit = 0, 4
    for i, width in enumerate((1, 2, 4, 6, 7, 1, 1, 1, 1)):
        total += ((flags >> bit) & ((1 << width) - 1)) * (unit << (8 - i))
        bit += width
    return total


class Rsc:
    """One RSC7 resource, decompressed; every read is bounds-checked."""

    def __init__(self, raw, name='resource'):
        if len(raw) < 16:
            raise ValueError(name + ': shorter than a resource header')
        magic, self.version, sf, gf = struct.unpack_from('<4sIII', raw)
        if magic != b'RSC7':
            hint = ' (RSC8 = GTA VI / GTA V Enhanced, not a legacy add-on file)' if magic == b'RSC8' else ''
            raise ValueError('%s: not an RSC7 resource%s' % (name, hint))
        self.name = name
        self.sys_n, self.gfx_n = pages(sf), pages(gf)
        if self.sys_n + self.gfx_n > 1 << 30:
            raise ValueError(name + ': segment sizes over 1 GB')
        d = zlib.decompressobj(-15)
        self.d = d.decompress(raw[16:], self.sys_n + self.gfx_n)
        if len(self.d) < self.sys_n:
            raise ValueError('%s: %d bytes after inflate, system segment %d' % (name, len(self.d), self.sys_n))

    def at(self, p, what='pointer'):
        if p == 0:
            return None
        k, o = p >> 28, p & 0x0FFFFFFF
        if k == 5 and o < self.sys_n:
            return o
        if k == 6 and self.sys_n + o < len(self.d):
            return self.sys_n + o
        raise ValueError('%s: bad %s %#x' % (self.name, what, p))

    def need(self, o, n):
        if o is None or o < 0 or o + n > len(self.d):
            raise ValueError('%s: read of %d bytes at %s outside the resource' % (self.name, n, o))

    def u8(self, o):
        self.need(o, 1)
        return self.d[o]

    def u16(self, o):
        self.need(o, 2)
        return struct.unpack_from('<H', self.d, o)[0]

    def u32(self, o):
        self.need(o, 4)
        return struct.unpack_from('<I', self.d, o)[0]

    def u64(self, o):
        self.need(o, 8)
        return struct.unpack_from('<Q', self.d, o)[0]

    def p(self, o, what='pointer'):
        return self.at(self.u64(o), what)

    def ptrs(self, o, n, what='pointer'):
        return [self.p(o + 8 * i, what) for i in range(n)]

    def cstr(self, o):
        if o is None:
            return None
        self.need(o, 1)
        end = self.d.find(b'\0', o, o + 256)
        return self.d[o:end if end >= 0 else o + 256].decode('latin-1')

    def array(self, o, dtype, n):
        dt = np.dtype(dtype)
        self.need(o, dt.itemsize * n)
        return np.frombuffer(self.d, dtype=dt, count=n, offset=o)


def _dec3n(a):
    w = a.view('<u4').reshape(-1).astype(np.int64)
    out = []
    for sh in (0, 10, 20):
        v = (w >> sh) & 0x3FF
        v = np.where(v >= 512, v - 1024, v)
        out.append(v / 511.0)
    return np.stack(out, 1)


def geometry(r, g):
    vb, ib = r.p(g + 0x18, 'vertex buffer'), r.p(g + 0x38, 'index buffer')
    if vb is None or ib is None:
        raise ValueError(r.name + ': geometry without vertex or index buffer')
    stride, n = r.u16(vb + 0x08), r.u32(vb + 0x18)
    data = r.p(vb + 0x10, 'vertex data') or r.p(vb + 0x20, 'vertex data')
    decl = r.p(vb + 0x30, 'vertex declaration')
    mask, dstride, types = r.u32(decl), r.u16(decl + 4), r.u64(decl + 8)
    if not n or n > 1 << 22 or stride != dstride or stride == 0:
        raise ValueError('%s: vertex buffer n=%d stride %d / declaration %d' % (r.name, n, stride, dstride))
    raw = r.array(data, np.uint8, stride * n).reshape(n, stride)
    comps, at = {}, 0
    for k in range(16):
        if not mask & (1 << k):
            continue
        t = (types >> (4 * k)) & 0xF
        if t not in _TYPES:
            raise ValueError('%s: semantic %s has component type %d' % (r.name, SEMANTICS[k], t))
        size, dec = _TYPES[t]
        a = np.ascontiguousarray(raw[:, at:at + size])
        comps[SEMANTICS[k]] = _dec3n(a) if t == 10 else dec(a).astype(np.float64)
        at += size
    if at != stride:
        raise ValueError('%s: declaration covers %d of %d bytes (mask %#x types %#x)' % (r.name, at, stride, mask, types))
    if 'position' not in comps or comps['position'].shape[1] < 3:
        raise ValueError(r.name + ': geometry without float3 positions')
    ni = r.u32(ib + 0x08)
    if ni % 3 or ni > 3 << 22:
        raise ValueError('%s: %d indices' % (r.name, ni))
    idx = r.array(r.p(ib + 0x10, 'index data'), '<u2', ni).astype(np.int64)
    if len(idx) and idx.max() >= n:
        raise ValueError('%s: index %d >= %d vertices' % (r.name, idx.max(), n))
    nb = r.u16(g + 0x72)
    bp = r.p(g + 0x68, 'bone ids') if nb else None
    bones = r.array(bp, '<u2', nb).tolist() if bp is not None else []
    return dict(v=comps, F=idx.reshape(-1, 3), bone_ids=bones, mask=mask, types=types)


def texture_names(r, sg):
    """ShaderGroup -> [{param hash: texture name or vec4 tuple}] per shader (name hash in key 'shader')."""
    if sg is None:
        return []
    out = []
    for s in r.ptrs(r.p(sg + 0x10, 'shaders'), r.u16(sg + 0x18), 'shader'):
        pp, name, pc = r.p(s + 0x00, 'params'), r.u32(s + 0x08), r.u8(s + 0x10)
        ent = [(r.u8(pp + 16 * i), r.u64(pp + 16 * i + 8)) for i in range(pc)] if pp is not None else []
        hashes_at = (pp or 0) + 16 * pc + sum(16 * t for t, _ in ent if t)
        d = {'shader': name}
        for i, (t, ptr) in enumerate(ent):
            h = r.u32(hashes_at + 4 * i)
            if t == 0:
                to = r.at(ptr, 'texture') if ptr else None
                d[h] = r.cstr(r.p(to + 0x28, 'texture name')) if to is not None else None
            else:
                o = r.at(ptr, 'vector') if ptr else None
                d[h] = tuple(r.array(o, '<f4', 4).tolist()) if o is not None else None
        out.append(d)
    return out


def textures(r, td):
    """TextureDictionary -> {name: dict(format, w, h, stride, levels, data=first level bytes)}."""
    out = {}
    if td is None:
        return out
    for t in r.ptrs(r.p(td + 0x30, 'textures'), r.u16(td + 0x38), 'texture'):
        name = r.cstr(r.p(t + 0x28, 'texture name'))
        w, h, stride, fmt, lv = r.u16(t + 0x50), r.u16(t + 0x52), r.u16(t + 0x56), r.u32(t + 0x58), r.u8(t + 0x5D)
        fname = TEX_FORMATS.get(fmt, '%#x' % fmt)
        rows = (h + 3) // 4 if fname in ('DXT1', 'DXT3', 'DXT5', 'ATI1', 'ATI2', 'BC7') else h
        n = stride * rows
        data = r.p(t + 0x70, 'texture data')
        out[name] = dict(format=fname, w=w, h=h, stride=stride, levels=lv,
                         data=bytes(r.array(data, np.uint8, n)) if data is not None and n else b'')
    return out


def drawable(r, o):
    sg = r.p(o + 0x10, 'shader group')
    shaders = texture_names(r, sg)
    embedded = textures(r, r.p(sg + 0x08, 'embedded textures')) if sg is not None else {}
    geoms = []
    lst = r.p(o + 0x50, 'model list')
    if lst is not None:
        for m in r.ptrs(r.p(lst, 'models'), r.u16(lst + 8), 'model'):
            gn = r.u16(m + 0x10)
            smap = r.p(m + 0x20, 'shader map')
            for j, g in enumerate(r.ptrs(r.p(m + 0x08, 'geometries'), gn, 'geometry')):
                gd = geometry(r, g)
                gd['shader'] = r.u16(smap + 2 * j) if smap is not None else 0
                geoms.append(gd)
    return dict(geoms=geoms, shaders=shaders, textures=embedded, skeleton=r.p(o + 0x18, 'skeleton') is not None)


def read(path, fmt=None):
    """.ydd / .ydr / .yft -> [(name, drawable dict)] (name = component name when the hash is a known one)."""
    raw = open(path, 'rb').read()
    ext = (fmt or path.lower().rsplit('.', 1)[-1]).lower()
    r = Rsc(raw, path.replace('\\', '/').rsplit('/', 1)[-1])
    if ext == 'ydd':
        n = r.u16(0x28)
        hp = r.p(0x20, 'hashes')
        hashes = r.array(hp, '<u4', n).tolist() if hp is not None else []
        ds = r.ptrs(r.p(0x30, 'drawables'), r.u16(0x38), 'drawable')
        return [(KNOWN.get(h, '%08x' % h) if i < len(hashes) else 'drawable%d' % i, drawable(r, d))
                for i, (h, d) in enumerate(zip(hashes + [0] * len(ds), ds))]
    if ext == 'ydr':
        return [('drawable', drawable(r, 0))]
    if ext == 'yft':
        return [('fragment', drawable(r, r.p(0x30, 'fragment drawable')))]
    raise ValueError('not a GTA V drawable file: ' + path)


def pick(items, part=None):
    """Which drawables to import: part = name / hex hash / 'all'; default = the first torso piece, else the first."""
    if part == 'all':
        return items
    if part:
        want = part.lower()
        sel = [it for it in items if want in (it[0], '%08x' % joaat(it[0])) or it[0] == want.rjust(8, '0')]
        if not sel:
            raise ValueError('no drawable %r (have %s)' % (part, ', '.join(n for n, _ in items)))
        return sel
    for comp in TORSO_ORDER:
        for it in items:
            if it[0].startswith(comp + '_'):
                return [it]
    return items[:1]


def to_gltf(V, front='-y'):
    """RAGE model space (Z up, facing -y, right hand at -x) -> glTF (Y up, front +Z, +X = the model's left)."""
    V = np.asarray(V, dtype=np.float64)
    if front == '-y':
        return np.stack([V[:, 0], V[:, 2], -V[:, 1]], 1)
    return np.stack([-V[:, 0], V[:, 2], V[:, 1]], 1)


def load(path, part=None, front='-y', fmt=None):
    """-> dict(V, F, N, UV, meta) like convert.load_model (glTF space), plus meta['gta5'] (parts, textures)."""
    fmt = (fmt or path.lower().rsplit('.', 1)[-1]).lower()
    items = pick(read(path, fmt), part)
    Vs, Fs, Ns, UVs, nb, flipped, info = [], [], [], [], 0, 0, []
    for name, d in items:
        for gi, g in enumerate(d['geoms']):
            P = g['v']['position'][:, :3]
            F = g['F']
            F = F[(F[:, 0] != F[:, 1]) & (F[:, 1] != F[:, 2]) & (F[:, 0] != F[:, 2])]
            N = g['v'].get('normal')
            N = N[:, :3] if N is not None else None
            fn = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]])
            if N is not None and len(F):
                agree = np.einsum('ij,ij->i', fn, N[F].mean(1))
                if (agree < 0).sum() > (agree > 0).sum():  # stored normals say the faces wind the other way
                    F = F[:, ::-1]
                    fn = -fn
                    flipped += 1
            if N is None:
                N = np.zeros_like(P)
                for k in range(3):
                    np.add.at(N, F[:, k], fn)
            N = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
            uv = g['v'].get('texcoord0')
            UVs.append(uv[:, :2] if uv is not None else np.full((len(P), 2), 0.5))
            Vs.append(to_gltf(P, front)), Ns.append(to_gltf(N, front)), Fs.append(F + nb)
            nb += len(P)
            sh = d['shaders'][g['shader']] if g['shader'] < len(d['shaders']) else {}
            info.append(dict(part=name, geometry=gi, verts=len(P), tris=len(F), diffuse=sh.get(DIFFUSE),
                             skinned='blendweights' in g['v'], bones=len(g['bone_ids'])))
    if not Vs:
        raise ValueError(path + ': no geometry in ' + ', '.join(n for n, _ in items))
    out = dict(V=np.concatenate(Vs), F=np.concatenate(Fs), N=np.concatenate(Ns), UV=np.concatenate(UVs))
    meta = dict(format='gta5-' + fmt, source=path.replace('\\', '/').rsplit('/', 1)[-1],
                gta5=dict(parts=[n for n, _ in items], geometries=info, winding_flipped=flipped, front=front,
                          embedded_textures=sorted(t for _, d in items for t in d['textures'])))
    meta.update(nv=int(len(out['V'])), ntri=int(len(out['F'])), has_uv=True,
                bbox=[out['V'].min(0).round(4).tolist(), out['V'].max(0).round(4).tolist()])
    out['meta'] = meta
    return out


# ------------------------------------------------------------------ textures (.ytd) -> RGBA (no Pillow on the server)

def _bc1_block_colours(c0, c1, alpha_mode=True):
    """BC1 palette; alpha_mode (DXT1 only) = c0 <= c1 gives 3 colours + transparent black. DXT3/5: always 4 colours."""
    def rgb(c):
        return np.stack([((c >> 11) & 31) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31], -1)
    a, b = rgb(c0.astype(np.int64)), rgb(c1.astype(np.int64))
    gt = (c0 > c1)[:, None] if alpha_mode else np.ones((len(c0), 1), bool)
    c2 = np.where(gt, (2 * a + b) // 3, (a + b) // 2)
    c3 = np.where(gt, (a + 2 * b) // 3, 0)
    pal = np.stack([a, b, c2, c3], 1)
    al = np.full((len(c0), 4), 255)
    if alpha_mode:
        al[:, 3] = np.where(gt[:, 0], 255, 0)
    return pal, al


def decode(tex):
    """First level -> HxWx4 uint8 (A8R8G8B8, X8R8G8B8, A8B8G8R8, L8, A8, DXT1/3/5); None for others (BC7, ATI)."""
    f, w, h, data = tex['format'], tex['w'], tex['h'], tex['data']
    blocky = f in ('DXT1', 'DXT3', 'DXT5')
    need = tex['stride'] * ((h + 3) // 4 if blocky else h)
    if f not in ('A8R8G8B8', 'X8R8G8B8', 'A8B8G8R8', 'L8', 'A8') and not blocky:
        return None
    row = (4 if f.startswith(('A8R', 'X8', 'A8B')) else 1) * w if not blocky else ((w + 3) // 4) * (8 if f == 'DXT1' else 16)
    if len(data) < need or tex['stride'] < row:
        raise ValueError('texture %dx%d %s: %d bytes, stride %d (need %d, row %d)' % (w, h, f, len(data), tex['stride'], need, row))
    if f in ('A8R8G8B8', 'X8R8G8B8', 'A8B8G8R8'):
        a = np.frombuffer(data, np.uint8)[:tex['stride'] * h].reshape(h, -1)[:, :w * 4].reshape(h, w, 4)
        a = a[:, :, [2, 1, 0, 3]].copy() if f != 'A8B8G8R8' else a.copy()
        if f == 'X8R8G8B8':
            a[:, :, 3] = 255
        return a
    if f in ('L8', 'A8'):
        a = np.frombuffer(data, np.uint8)[:tex['stride'] * h].reshape(h, -1)[:, :w]
        return np.stack([a, a, a, np.full_like(a, 255)] if f == 'L8' else [a * 0 + 255] * 3 + [a], -1)
    bw, bh = (w + 3) // 4, (h + 3) // 4
    bs = 8 if f == 'DXT1' else 16
    blk = np.frombuffer(data, np.uint8)[:tex['stride'] * bh].reshape(bh, -1)[:, :bw * bs].reshape(bw * bh, bs)
    col = blk[:, bs - 8:]
    c0 = col[:, 0].astype(np.uint16) | (col[:, 1].astype(np.uint16) << 8)
    c1 = col[:, 2].astype(np.uint16) | (col[:, 3].astype(np.uint16) << 8)
    pal, pal_a = _bc1_block_colours(c0, c1, alpha_mode=(f == 'DXT1'))
    bits = col[:, 4:8].copy().view('<u4')[:, 0].astype(np.int64)
    sel = np.stack([(bits >> (2 * i)) & 3 for i in range(16)], 1)
    rgb = np.take_along_axis(pal, sel[:, :, None].repeat(3, 2), 1)
    if f == 'DXT1':
        alpha = np.take_along_axis(pal_a, sel, 1)
    elif f == 'DXT3':
        ab = blk[:, :8].astype(np.int64)
        alpha = np.stack([((ab[:, i // 2] >> (4 * (i % 2))) & 15) * 17 for i in range(16)], 1)
    else:
        a0, a1 = blk[:, 0].astype(np.int64), blk[:, 1].astype(np.int64)
        ab = np.zeros(len(blk), np.int64)
        for i in range(6):
            ab |= blk[:, 2 + i].astype(np.int64) << (8 * i)
        idx = np.stack([(ab >> (3 * i)) & 7 for i in range(16)], 1)
        lut = np.stack([a0, a1] + [np.where(a0 > a1, ((7 - k) * a0 + k * a1) // 7, ((5 - k) * a0 + k * a1) // 5)
                                   for k in range(1, 5)] +
                       [np.where(a0 > a1, (2 * a0 + 5 * a1) // 7, 0), np.where(a0 > a1, (a0 + 6 * a1) // 7, 255)], 1)
        alpha = np.take_along_axis(lut, idx, 1)
    px = np.concatenate([rgb, alpha[:, :, None]], 2).reshape(bh, bw, 4, 4, 4).transpose(0, 2, 1, 3, 4)
    return px.reshape(bh * 4, bw * 4, 4)[:h, :w].astype(np.uint8)


def write_png(path, rgba):
    """Minimal RGBA8 PNG writer (zlib only)."""
    h, w = rgba.shape[:2]
    raw = b''.join(b'\0' + rgba[y].tobytes() for y in range(h))

    def chunk(t, b):
        return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xFFFFFFFF)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) +
                chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))


def read_ytd(path):
    raw = open(path, 'rb').read()
    r = Rsc(raw, path.replace('\\', '/').rsplit('/', 1)[-1])
    return textures(r, 0)
