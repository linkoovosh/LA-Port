"""The garment helper's reader: every kind of picture, file and layout players bring, compared with what went in.

Pictures are written with Pillow (JPEG in all its usual kinds, TGA, BMP, DDS) and read back pixel by pixel. Models are made
up here: the points, faces, layout and colours the reader returns are compared with the ones written.
"""
import io
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

import _garment_fixtures as F
from garment_studio import ENV, FLAGS, root


class Read:
    """the blocks of garment_reader.cpp, one per file"""
    def __init__(self, exe, tmp, files):
        out = tmp/'read.bin'
        r = subprocess.run([str(exe), str(out), *map(str, files)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=ENV)
        lines = r.stdout.splitlines()
        assert r.returncode == 0 and len(lines) == len(files), r.stdout[-3000:]
        self.d, self.o, self.seen = out.read_bytes(), 0, {}
        for f, line in zip(files, lines):
            self.seen[Path(f).name] = (line, self.block(line) if line.startswith('ok ') else None)
        assert self.o == len(self.d)

    def word(self):
        self.o += 4
        return struct.unpack_from('<i', self.d, self.o-4)[0]

    def rows(self, dtype, width):
        n = self.word()
        a = np.frombuffer(self.d, dtype, n*width, self.o)
        self.o += a.nbytes
        return a.reshape(-1, width) if width > 1 else a

    def pixels(self, w, h):
        a = np.frombuffer(self.d, 'u1', w*h*4, self.o).reshape(h, w, 4)
        self.o += a.nbytes
        return a

    def block(self, line):
        if line.startswith('ok picture'):
            return self.pixels(self.word(), self.word())
        parts = []
        for _ in range(self.word()):
            picture, c = self.word(), self.word()
            parts.append(dict(picture=picture, colour=(c >> 16, c >> 8 & 255, c & 255), pos=self.rows('<f4', 3), uv=self.rows('<f4', 2), tint=self.rows('u1', 3),
                              idx=self.rows('<u4', 1).reshape(-1, 3)))
        return parts, [self.pixels(self.word(), self.word()) for _ in range(self.word())]

    def __getitem__(self, name):
        line, block = self.seen[name]
        assert block is not None, name+': '+line
        return block

    def line(self, name):
        return self.seen[name][0]


def soft(w, h):
    """a picture without sharp edges (each decoder blends the thinner colour planes of a JPEG in its own way)"""
    y, x = np.mgrid[0:h, 0:w]
    a = np.stack([128+110*np.sin(x/w*7), 128+110*np.cos(y/h*5+x/w*2), 90+70*np.sin((x+y)/(w+h)*9)], axis=2)
    return Image.fromarray(np.clip(np.round(a), 0, 255).astype('u1'))


def save(im, path, **kw):
    path.parent.mkdir(parents=True, exist_ok=True)
    im.save(path, **kw)
    return path


def off(a, b):
    return float(np.abs(np.asarray(a, float)-np.asarray(b, float)).mean())


def pictures(tmp):
    im = soft(203, 141)
    yield save(im, tmp/'plain.jpg', quality=95), 1.2
    yield save(im, tmp/'full.jpg', quality=95, subsampling=0), .8
    yield save(im, tmp/'progressive.jpg', quality=95, progressive=True), 1.2
    yield save(im, tmp/'progressive_full.jpg', quality=95, progressive=True, subsampling=0), .8
    yield save(im, tmp/'progressive_422.jpg', quality=95, progressive=True, subsampling=1), 1.2
    yield save(im, tmp/'restarts.jpg', quality=95, restart_marker_blocks=5), 1.2
    yield save(im, tmp/'progressive_restarts.jpg', quality=95, progressive=True, restart_marker_blocks=7), 1.2
    yield save(im.convert('L'), tmp/'grey.jpg', quality=95), .8
    yield save(im.convert('L'), tmp/'progressive_grey.jpg', quality=95, progressive=True), .8
    yield save(im.convert('CMYK'), tmp/'cmyk.jpg', quality=95), 3.
    yield save(im.convert('CMYK'), tmp/'progressive_cmyk.jpg', quality=95, progressive=True), 3.
    yield save(im, tmp/'rough.jpg', quality=12, progressive=True), 3.
    cut = (tmp/'progressive.jpg').read_bytes()
    (tmp/'noend.jpg').write_bytes(cut[:-2])          # (many files on the net miss the last two bytes)
    yield tmp/'noend.jpg', 1.2
    alpha = im.convert('RGBA')
    alpha.putalpha(Image.fromarray((np.mgrid[0:141, 0:203][1] % 256).astype('u1')))
    for kind, pic in (('rgb', im), ('rgba', alpha), ('grey', im.convert('L')), ('palette', im.quantize(200))):
        for name, kw in ((kind+'.tga', {}), (kind+'_rle.tga', dict(compression='tga_rle')), (kind+'.png', {})):
            yield save(pic, tmp/name, **kw), 0.
    for kind, pic in (('rgb', im), ('grey', im.convert('L')), ('palette', im.quantize(200))):
        yield save(pic, tmp/(kind+'.bmp')), 0.
    four = alpha.resize((204, 140))
    yield save(four, tmp/'rgba.dds'), 0.
    yield save(four.convert('RGB'), tmp/'rgb.dds'), 0.
    for kind in ('DXT1', 'DXT3', 'DXT5'):
        yield save(four, tmp/(kind+'.dds'), pixel_format=kind), 1.5


def dome(n=9):
    """a small open shape that fits no axis twice: points, normals, layout, faces"""
    v, u = np.mgrid[0:n, 0:n]/(n-1)
    p = np.stack([(u-.5)*.6, v*.9+.6, .2*np.sin(u*3)*(1-v*.5)], axis=2).reshape(-1, 3)
    i = np.arange(n*n).reshape(n, n)
    q = np.stack([i[:-1, :-1], i[:-1, 1:], i[1:, 1:], i[1:, :-1]], axis=-1).reshape(-1, 4)
    f = np.concatenate([q[:, [0, 1, 2]], q[:, [0, 2, 3]]])
    nrm = np.tile([0., 0., 1.], (len(p), 1))
    return p, nrm, np.stack([u, 1-v], axis=2).reshape(-1, 2), f


def gltf(tmp, name, picture, uv=None, quant=False, sparse=False, transform=None, colours=None, bare=False, second_uv=None):
    p, n, t, f = dome()
    t = t if uv is None else uv
    g = F.Gltf()
    mat = g.material('cloth', texture=g.image(picture, 'image/jpeg' if picture[:2] == b'\xff\xd8' else 'image/png'))
    at = {}
    node = dict(name='cloth', mesh=0)
    if quant:                                        # what gltfpack and most web tools write
        lo, e = p.min(0), float(np.ptp(p, axis=0).max())
        four = np.zeros((len(p), 4), '<u2')
        four[:, :3] = np.round((p-lo)/e*65535)
        at['POSITION'] = g.acc(four, 5123, 'VEC3')
        g.doc['accessors'][at['POSITION']]['normalized'] = True
        g.doc['bufferViews'][g.doc['accessors'][at['POSITION']]['bufferView']]['byteStride'] = 8
        small = np.zeros((len(p), 4), 'i1')
        small[:, :3] = np.round(n*127)
        at['NORMAL'] = g.acc(small, 5120, 'VEC3')
        g.doc['accessors'][at['NORMAL']]['normalized'] = True
        g.doc['bufferViews'][g.doc['accessors'][at['NORMAL']]['bufferView']]['byteStride'] = 4
        half = np.round(t*65535).astype('<u2')
        at['TEXCOORD_0'] = g.acc(half, 5123, 'VEC2')
        g.doc['accessors'][at['TEXCOORD_0']]['normalized'] = True
        node.update(scale=[e]*3, translation=lo.tolist())
        g.doc['extensionsUsed'] = g.doc['extensionsRequired'] = ['KHR_mesh_quantization']
    else:
        q = p.astype('<f4')
        if sparse:
            k = np.arange(5, len(p), 3)
            q = q.copy()
            q[k] = 0
        at['POSITION'] = g.acc(q, 5126, 'VEC3', True)
        if sparse:
            g.doc['accessors'][at['POSITION']]['sparse'] = dict(count=len(k), indices=dict(bufferView=g.view(k.astype('<u2').tobytes()), componentType=5123),
                                                              values=dict(bufferView=g.view(p[k].astype('<f4').tobytes())))
        at['NORMAL'] = g.acc(n.astype('<f4'), 5126, 'VEC3')
        at['TEXCOORD_0'] = g.acc(t.astype('<f4'), 5126, 'VEC2')
        if second_uv is not None:
            at['TEXCOORD_1'] = g.acc(second_uv.astype('<f4'), 5126, 'VEC2')
    if colours is not None:
        at['COLOR_0'] = g.acc(colours, 5126 if colours.dtype.kind == 'f' else 5121, 'VEC%d' % colours.shape[1])
        g.doc['accessors'][at['COLOR_0']]['normalized'] = colours.dtype.kind != 'f'
    if transform:
        g.doc['materials'][mat]['pbrMetallicRoughness']['baseColorTexture'].update(transform)
        g.doc.setdefault('extensionsUsed', []).append('KHR_texture_transform')
    g.doc['meshes'].append(dict(name='cloth', primitives=[dict(attributes=at, indices=g.acc(f.astype('<u4').ravel(), 5125, 'SCALAR'), material=mat)]))
    nodes = [g.node(**node)]
    if bare:                                         # a zip: no layout, its own colour
        g.material('zip', (.2, .4, .6, 1))
        g.doc['meshes'].append(dict(name='zip', primitives=[dict(attributes=dict(POSITION=g.acc((p*[.05, 1, 1]+[0, 0, .01]).astype('<f4'), 5126, 'VEC3', True)),
                                                                  indices=g.acc(f.astype('<u4').ravel(), 5125, 'SCALAR'), material=1)]))
        nodes.append(g.node(name='zip', mesh=1))
    g.doc['scenes'][0]['nodes'] = nodes
    path = tmp/(name+'.glb')
    path.write_bytes(g.glb())
    return path


def obj(tmp, name, mtllib='cloth.mtl', material='Cloth', mtl=None, files=(), colours=None, mtl_name=None):
    p, n, t, f = dome()
    r = tmp/name
    r.mkdir(parents=True)
    s = ['mtllib '+mtllib] if mtllib else []
    for i, x in enumerate(p):
        s.append('v %.6f %.6f %.6f' % tuple(x)+(' %.4f %.4f %.4f' % tuple(colours[i]) if colours is not None else ''))
    s += ['vt %.6f %.6f' % (x[0], 1-x[1]) for x in t]
    if material:
        s.append('usemtl '+material)
    s += ['f '+' '.join('%d/%d' % (i+1, i+1) for i in q) for q in f]
    (r/(name+'.obj')).write_text('\n'.join(s)+'\n')
    if mtl is not None:
        (r/(mtl_name or mtllib)).write_text(mtl)
    for where, data in files:
        (r/where).parent.mkdir(parents=True, exist_ok=True)
        (r/where).write_bytes(data)
    return r/(name+'.obj')


def soup(p, f):
    t = p[f].astype('<f4')
    n = np.cross(t[:, 1]-t[:, 0], t[:, 2]-t[:, 0])
    return t, (n/np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)).astype('<f4')


def models(tmp, png, other):
    p, n, t, f = dome()
    rgb = np.clip(np.stack([t[:, 0], t[:, 1], np.full(len(t), .25)], axis=1), 0, 1)
    yield gltf(tmp, 'plain', png)
    yield gltf(tmp, 'quantised', png, quant=True)
    yield gltf(tmp, 'sparse', png, sparse=True)
    move = dict(offset=[.25, -.125], scale=[2., .5], rotation=.3)
    yield gltf(tmp, 'moved', png, transform=dict(extensions=dict(KHR_texture_transform=move)))
    yield gltf(tmp, 'moved_second', png, second_uv=t[:, ::-1]*3, transform=dict(texCoord=0, extensions=dict(KHR_texture_transform=dict(texCoord=1, scale=[.5, .5]))))
    yield gltf(tmp, 'second', png, second_uv=t[:, ::-1]*3, transform=dict(texCoord=1))
    yield gltf(tmp, 'painted', png, colours=np.column_stack([rgb, np.ones(len(t))]).astype('<f4'))
    yield gltf(tmp, 'painted_bytes', png, colours=np.column_stack([np.round(rgb*255), np.full(len(t), 255)]).astype('u1'))
    yield gltf(tmp, 'white', png, colours=np.ones((len(t), 4), '<f4'))
    yield gltf(tmp, 'zip', png, bare=True)
    kd = 'newmtl Cloth\nKd 1 1 1\nmap_Kd %s\n'
    yield obj(tmp, 'usual', mtl=kd % 'a.png', files=[('a.png', png)])
    yield obj(tmp, 'spaces', mtllib='my cloth.mtl', material='Blue Cloth', mtl='newmtl Blue Cloth\nKd 1 1 1\nmap_Kd my blue cloth 1.png\n', files=[('my blue cloth 1.png', png)])
    yield obj(tmp, 'folder', mtl=kd % 'a.png', files=[('textures/a.png', png)])
    yield obj(tmp, 'deep', mtl=kd % 'a.png', files=[('source/maps/2k/a.png', png)])
    yield obj(tmp, 'author', mtl=kd % 'C:\\Users\\someone\\Desktop\\My Work\\a.png', files=[('textures/a.png', png)])
    yield obj(tmp, 'other_kind', mtl=kd % 'a.tga', files=[('textures/a.png', png)])
    yield obj(tmp, 'options', mtl=kd % '-blendu on -s 2 0.5 1 -o 0.25 0.125 0 -bm 1 a.png', files=[('a.png', png)])
    yield obj(tmp, 'own_mtl', mtllib='', mtl=kd % 'a.png', mtl_name='own_mtl.mtl', files=[('a.png', png)])
    yield obj(tmp, 'ambient', mtl='newmtl Cloth\nKd 1 1 1\nmap_Ka a.png\n', files=[('a.png', png)])
    yield obj(tmp, 'lost_mtl', files=[('textures/Cloth_BaseColor.png', png), ('textures/Cloth_Normal.png', other), ('textures/Cloth_Roughness.png', other)])
    yield obj(tmp, 'grey_mtl', mtl='newmtl Cloth\nKd 0.8 0.8 0.8\n', files=[('textures/Cloth_diffuse.png', png), ('textures/other.png', other)])
    yield obj(tmp, 'red_mtl', mtl='newmtl Cloth\nKd 1 0 0\n', files=[('textures/Cloth_diffuse.png', png)])
    yield obj(tmp, 'missing', mtl=kd % 'gone.png', files=[('unrelated.png', other)])
    yield obj(tmp, 'above', mtl=kd % '..\\..\\outside.png')
    (tmp/'outside.png').write_bytes(other)
    yield obj(tmp, 'painted_points', mtllib='', material='', colours=rgb)
    # sixty materials that name no picture and one picture beside them; one picture under three names
    one = obj(tmp, 'sixty', mtllib='', material='', files=[('sixty_diffuse.png', png)])
    lines = one.read_text().splitlines()
    for k, i in enumerate(i for i, x in enumerate(list(lines)) if x.startswith('f ')):
        lines[i] = 'usemtl m%d\n%s' % (k % 60, lines[i])
    one.write_text('\n'.join(lines)+'\n')
    yield one
    one = obj(tmp, 'spelled', material='', mtl=''.join('newmtl m%d\nKd 1 1 1\nmap_Kd %s\n' % (k, x) for k, x in enumerate(('textures/a.png', 'A.PNG', 'D:\\work\\a.png'))),
              files=[('textures/a.png', png)])
    lines = one.read_text().splitlines()
    for k, i in enumerate(i for i, x in enumerate(list(lines)) if x.startswith('f ')):
        lines[i] = 'usemtl m%d\n%s' % (k % 3, lines[i])
    one.write_text('\n'.join(lines)+'\n')
    yield one
    # STL and PLY
    tri, nn = soup(p, f)
    rec = np.zeros(len(f), np.dtype([('n', '<f4', 3), ('v', '<f4', (3, 3)), ('a', '<u2')]))
    rec['n'], rec['v'] = nn, tri
    (tmp/'binary.stl').write_bytes(b'solid made by a tool that starts like the text kind'.ljust(80, b' ')+struct.pack('<I', len(f))+rec.tobytes())
    (tmp/'text.stl').write_text('solid cloth\n'+''.join('facet normal %g %g %g\nouter loop\n' % tuple(a)+''.join('vertex %.7g %.7g %.7g\n' % tuple(x) for x in b)+'endloop\nendfacet\n'
                                                      for a, b in zip(nn, tri))+'endsolid cloth\n')
    yield tmp/'binary.stl'
    yield tmp/'text.stl'
    c = np.round(rgb*255).astype('u1')
    for name, order in (('little', '<'), ('big', '>')):
        head = 'ply\nformat binary_%s_endian 1.0\ncomment made up\nelement vertex %d\nproperty float x\nproperty float y\nproperty float z\nproperty uchar red\nproperty uchar green\n' \
               'property uchar blue\nelement face %d\nproperty list uchar int vertex_indices\nend_header\n' % (name, len(p), len(f))
        v = np.zeros(len(p), np.dtype([('p', order+'f4', 3), ('c', 'u1', 3)]))
        v['p'], v['c'] = p, c
        g = np.zeros(len(f), np.dtype([('n', 'u1'), ('i', order+'i4', 3)]))
        g['n'], g['i'] = 3, f
        (tmp/(name+'.ply')).write_bytes(head.encode()+v.tobytes()+g.tobytes())
        yield tmp/(name+'.ply')
    (tmp/'cloth.png').write_bytes(png)
    (tmp/'text.ply').write_text('ply\nformat ascii 1.0\ncomment TextureFile cloth.png\nelement vertex %d\nproperty float x\nproperty float y\nproperty float z\nproperty float s\nproperty float t\n'
                                'element face %d\nproperty list uchar int vertex_indices\nend_header\n' % (len(p), len(f)) +
                                ''.join('%.7g %.7g %.7g %.7g %.7g\n' % (*a, b[0], 1-b[1]) for a, b in zip(p, t))+''.join('3 %d %d %d\n' % tuple(q) for q in f))
    yield tmp/'text.ply'


def refused(tmp, png):
    im = Image.open(io.BytesIO(png)).convert('RGB')
    d = bytearray((tmp/'plain.jpg').read_bytes())
    d[d.index(b'\xff\xc0')+1] = 0xc9                  # arithmetic coding
    (tmp/'arithmetic.jpg').write_bytes(d)
    yield tmp/'arithmetic.jpg', 'rare kind'
    yield save(im, tmp/'web.webp'), 'WebP picture'
    (tmp/'text.png').write_bytes(b'this is no picture at all, but a line of text')
    yield tmp/'text.png', 'cannot read (PNG, JPEG, TGA, BMP and DDS work)'
    huge = bytearray(png)
    huge[16:24] = struct.pack('>II', 8193, 8193)      # (the checksum of the header is redone)
    huge[29:33] = struct.pack('>I', __import__('zlib').crc32(bytes(huge[12:29])) & 0xffffffff)
    (tmp/'huge.png').write_bytes(huge)
    yield tmp/'huge.png', 'too large'
    big = bytearray((tmp/'rgb.tga').read_bytes())
    struct.pack_into('<HH', big, 12, 20000, 20000)
    (tmp/'huge.tga').write_bytes(big)
    yield tmp/'huge.tga', 'too large'
    dds = bytearray((tmp/'DXT1.dds').read_bytes())
    (tmp/'short.dds').write_bytes(dds[:len(dds)//2])
    yield tmp/'short.dds', 'ends early'
    (tmp/'short.stl').write_bytes((tmp/'binary.stl').read_bytes()[:400])
    yield tmp/'short.stl', ''
    (tmp/'short.ply').write_bytes((tmp/'little.ply').read_bytes()[:700])
    yield tmp/'short.ply', ''
    (tmp/'wild.ply').write_bytes((tmp/'little.ply').read_bytes().replace(b'element vertex 81', b'element vertex 99999999'))
    yield tmp/'wild.ply', ''
    # corners and lengths that are not a number, elements that promise much and hold nothing, a picture without end
    head = 'ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nelement face 1\nproperty list %s %s vertex_indices\nend_header\n0 0 0\n1 0 0\n0 1 0\n'
    (tmp/'nan_corner.ply').write_text(head % ('uchar', 'float')+'3 0 1 nan\n')
    yield tmp/'nan_corner.ply', 'points past its vertices'
    (tmp/'nan_alone.ply').write_text('ply\nformat ascii 1.0\nelement face 1\nproperty list uchar float vertex_indices\nend_header\n3 nan nan nan\n')
    yield tmp/'nan_alone.ply', 'points past its vertices'
    (tmp/'nan_length.ply').write_text(head % ('float', 'int')+'nan 0 1 2\n')
    yield tmp/'nan_length.ply', 'damaged face'
    (tmp/'two_lists.ply').write_bytes(b'ply\nformat binary_little_endian 1.0\n'+b'element vertex 1500000\nproperty uchar q\n'*2+b'end_header\n'+bytes(3000000))
    yield tmp/'two_lists.ply', 'too large'
    (tmp/'hollow.ply').write_text('ply\nformat ascii 1.0\n'+'element vertex 2000000\n'*400+'element x 50000000\n'*40000+'end_header\n')
    yield tmp/'hollow.ply', 'no mesh in the PLY'
    d = (tmp/'progressive.jpg').read_bytes()
    first = d.index(b'\xff\xda')                       # the first pass over the picture, up to the next marker
    after = next(i for i in range(first+2, len(d)) if d[i] == 255 and d[i+1] not in (0, *range(0xd0, 0xd8)))
    (tmp/'scans.jpg').write_bytes(d[:first]+d[first:after]*250+d[after:])
    yield tmp/'scans.jpg', 'too many scans'
    (tmp/'model.dae').write_text('<COLLADA/>')
    yield tmp/'model.dae', 'not a model Modmee reads (.glb, .gltf, .vrm, .obj, .fbx, .stl or .ply)'


def main():
    with tempfile.TemporaryDirectory(prefix='modmee-reader-') as tmp:
        tmp = Path(tmp)
        exe = tmp/'garment_reader'
        subprocess.run(FLAGS+['tests/garment_reader.cpp', '-o', str(exe)], cwd=root, check=True)
        # 1. pictures, against Pillow
        want = list(pictures(tmp))
        got = Read(exe, tmp, [p for p, _ in want])
        for p, most in want:
            true = np.asarray(Image.open(tmp/'progressive.jpg' if p.name == 'noend.jpg' else p).convert('RGBA'))
            assert got[p.name].shape == true.shape, p.name
            d = off(got[p.name], true)
            assert d <= most, '%s: %.2f away from Pillow' % (p.name, d)
        print('PASS pictures: %d files, every one like Pillow reads it' % len(want))
        # 2. models
        small = io.BytesIO()
        soft(96, 64).save(small, 'PNG')
        other = io.BytesIO()
        Image.new('RGB', (32, 32), (255, 0, 255)).save(other, 'PNG')
        png = small.getvalue()
        files = list(models(tmp, png, other.getvalue()))
        got = Read(exe, tmp, files)
        p, n, t, f = dome()
        pic = np.asarray(Image.open(io.BytesIO(png)).convert('RGBA'))
        rgb = np.clip(np.stack([t[:, 0], t[:, 1], np.full(len(t), .25)], axis=1), 0, 1)

        def corners(part):
            return part['pos'][part['idx']]

        def same(name, uv=t, picture=True, parts=1, tol=2e-5):
            block, pics = got[name]
            assert len(block) == parts, name
            a = block[0]
            assert np.abs(corners(a)-p[f]).max() < tol, (name, np.abs(corners(a)-p[f]).max())
            if picture:
                assert a['picture'] >= 0, (name, got.line(name))
                assert np.array_equal(pics[a['picture']], pic), (name, 'another picture')
                assert np.abs(a['uv'][a['idx']]-uv[f]).max() < 1e-4, (name, 'layout', np.abs(a['uv'][a['idx']]-uv[f]).max())
            else:
                assert a['picture'] < 0, (name, got.line(name))
            return a
        same('plain.glb')
        same('quantised.glb')
        same('sparse.glb')
        c, s = np.cos(.3), np.sin(.3)                # (the formula of the glTF extension)
        q = t*[2., .5]
        same('moved.glb', np.stack([c*q[:, 0]+s*q[:, 1]+.25, -s*q[:, 0]+c*q[:, 1]-.125], axis=1))
        same('moved_second.glb', t[:, ::-1]*1.5)
        same('second.glb', t[:, ::-1]*3)
        srgb = np.where(rgb <= .0031308, rgb*12.92, 1.055*np.maximum(rgb, 1e-9)**(1/2.4)-.055)*255
        for name in ('painted.glb', 'painted_bytes.glb'):
            a = same(name)
            assert np.abs(a['tint'][a['idx']]-srgb[f]).max() <= 3, name
        assert not len(same('white.glb')['tint'])
        block, pics = got['zip.glb']
        assert len(block) == 2 and block[0]['picture'] == 0 and block[1]['picture'] < 0 and not len(block[1]['uv'])
        print('PASS glTF: quantised, sparse, moved and second layouts, painted points, a mesh without a layout')
        for name in ('usual', 'spaces', 'folder', 'deep', 'author', 'other_kind', 'own_mtl', 'ambient', 'lost_mtl', 'grey_mtl'):
            same(name+'.obj')
        same('options.obj', np.stack([t[:, 0]*2+.25, 1-((1-t[:, 1])*.5+.125)], axis=1))
        assert 'found with it' in got.line('lost_mtl.obj') and 'found with it' in got.line('grey_mtl.obj')
        assert same('red_mtl.obj', picture=False)['colour'] == (255, 0, 0)
        for name in ('missing.obj', 'above.obj'):
            same(name, picture=False)
            assert 'not' in got.line(name).split('|', 1)[1], got.line(name)
        a = same('painted_points.obj', picture=False)
        assert np.abs(a['tint'][a['idx']]-rgb[f]*255).max() <= 1.5
        for name, count in (('sixty.obj', 60), ('spelled.obj', 3)):
            block, pics = got[name]
            assert len(block) == count and len(pics) == 1 and all(a['picture'] == 0 for a in block), (name, len(block), len(pics))
            assert np.array_equal(pics[0], pic) and got.line(name).count('found with it') == (name == 'sixty.obj'), got.line(name)
        print('PASS OBJ: one picture for many materials is read once; names with spaces, nested folders, the author\'s own path, map options, lost and plain material files')
        for name in ('binary.stl', 'text.stl'):
            same(name, picture=False)
        for name in ('little.ply', 'big.ply'):
            a = same(name, picture=False)
            assert np.abs(a['tint'][a['idx']].astype(int)-np.round(rgb*255)[f]).max() <= 1, name
        same('text.ply')
        print('PASS STL and PLY: binary and text, both byte orders, painted points, a picture')
        # 3. what is refused says why, and nothing crashes
        bad = list(refused(tmp, png))
        got = Read(exe, tmp, [x for x, _ in bad])
        for path, words in bad:
            line = got.line(path.name)
            assert line.startswith('refused ') and words in line, line
        rng = np.random.default_rng(5)
        torn = []
        for path in [tmp/x for x in ('progressive.jpg', 'progressive_cmyk.jpg', 'restarts.jpg', 'rgba_rle.tga', 'palette.bmp', 'DXT5.dds', 'little.ply', 'text.ply', 'binary.stl', 'quantised.glb', 'sparse.glb')]:
            for k in range(24):                      # a few bytes changed or the end cut off
                d = bytearray(path.read_bytes())
                for at in rng.integers(0, len(d) if k % 2 else min(len(d), 700), 6):
                    d[at] = rng.integers(0, 256)
                torn.append(tmp/('torn%d_%s' % (k, path.name)))
                torn[-1].write_bytes(d[:len(d)*3//4] if k % 5 == 4 else d)
        seen = Read(exe, tmp, torn)
        print('PASS refused: %d kinds with a reason; %d damaged files, none crashes (%d still readable)' % (len(bad), len(torn), sum(v[1] is not None for v in seen.seen.values())))


if __name__ == '__main__':
    main()
