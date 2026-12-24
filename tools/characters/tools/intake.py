"""Take in what exporters really write, before the strict reader looks at it.

Players' files are fine glTF more often than they are tidy glTF. Older UniVRM versions neither pad their chunks nor
the lengths, packers store points as small integers, web tools save pictures as WebP, and a PBR character carries far
more picture data than the one colour map a character here can use. None of that is a reason to refuse a model.
What we really cannot read is named, with the way out.

Own code, after the glTF 2.0 specification (sections 3.6 to 3.9 and 4.4). Sizes are checked before anything is decoded.
"""
import io
import json
import struct

from PIL import Image

FILE_LIMIT = 256 << 20       # the picked file, with everything in it
JSON_LIMIT = 16 << 20
SIDE = 4096                  # a colour map is brought down to this: the whole atlas has 2048 x 2048
PIXELS = 64 * 1024 * 1024    # colour maps of one model together
HUGE = 8192 * 8192           # never decode more than this at once
MANY = 256                   # colour maps of one model

# Extensions a file may demand without changing what we read from it.
HARMLESS = ('KHR_materials_', 'VRMC_', 'KHR_lights_', 'KHR_xmp', 'KHR_node_', 'KHR_animation_', 'EXT_lights_', 'VRM')
KNOWN = {'KHR_texture_transform', 'KHR_mesh_quantization', 'EXT_texture_webp'}
PACKED = {'KHR_draco_mesh_compression', 'EXT_meshopt_compression', 'KHR_meshopt_compression'}
COMPRESSED = 'this model is saved with mesh compression (Draco or Meshopt). Export it again without compression'
LARGE = 'a picture of this model is larger than 8192 x 8192. Export it with a smaller texture'
KTX = 'the pictures of this model are saved as KTX2. Export it again with PNG or JPEG pictures'


def require(ok, message):
    if not ok:
        raise ValueError(message)


def split(data):
    """The description and the binary part of a GLB, padded or not."""
    require(len(data) >= 20 and data[:4] == b'glTF' and struct.unpack_from('<I', data, 4)[0] == 2, 'expected GLB v2')
    total = struct.unpack_from('<I', data, 8)[0]
    require(28 <= total <= len(data), 'truncated GLB')
    require(not bytes(data[total:]).strip(b'\0 \r\n'), 'extra data after the model')
    n, tag = struct.unpack_from('<I4s', data, 12)
    require(tag == b'JSON' and 0 < n <= JSON_LIMIT, 'invalid GLB chunk')
    require(20 + n <= total, 'truncated GLB')
    doc = json.loads(bytes(data[20:20 + n]).rstrip(b'\0 \r\n'))
    require(isinstance(doc, dict), 'invalid GLB chunk')
    at = 20 + n
    if n % 4 and data[at + 4:at + 8] != b'BIN\0':
        at += -n % 4         # the length leaves out the padding, the file has it
    if at + 8 > total:
        return doc, b''
    n, tag = struct.unpack_from('<I4s', data, at)
    require(tag == b'BIN\0', 'invalid GLB chunk')
    require(at + 8 + n <= total, 'truncated GLB')
    return doc, bytes(data[at + 8:at + 8 + n])


def extensions(j):
    """Refuse only what we cannot read, and say what to do about it."""
    needed = set(j.get('extensionsRequired', []))
    require(not needed & PACKED, COMPRESSED)
    require('KHR_texture_basisu' not in needed, KTX)
    odd = sorted(x for x in needed - KNOWN if not str(x).startswith(HARMLESS))
    require(not odd, 'this model needs a glTF extension Modmee does not read: ' + ', '.join(map(str, odd))[:80])


def gloss(j):
    """The older specular-glossiness materials: their diffuse colour is the base colour. A supplied
    metallic-roughness picture goes first."""
    for m in j.get('materials', []):
        spec = (m.get('extensions') or {}).get('KHR_materials_pbrSpecularGlossiness') or {}
        if spec:
            pbr = m.setdefault('pbrMetallicRoughness', {})
            if 'baseColorTexture' not in pbr:
                if 'diffuseTexture' in spec:
                    pbr['baseColorTexture'] = spec['diffuseTexture']
                pbr['baseColorFactor'] = spec.get('diffuseFactor', pbr.get('baseColorFactor', [1, 1, 1, 1]))


def colour_images(j):
    """The pictures a character can use: the base colour maps."""
    used = set()
    for m in j.get('materials', []):
        tex = (m.get('pbrMetallicRoughness') or {}).get('baseColorTexture')
        if tex:
            index = tex.get('index')
            textures = j.get('textures', [])
            require(type(index) is int and 0 <= index < len(textures), 'invalid index')
            used.add(textures[index].get('source'))
    return used


def kind(raw):
    if raw[:8] == b'\x89PNG\r\n\x1a\n':
        return 'PNG'
    if raw[:3] == b'\xff\xd8\xff':
        return 'JPEG'
    if raw[:4] == b'RIFF' and raw[8:12] == b'WEBP':
        return 'WEBP'
    if raw[:2] == b'BM':
        return 'BMP'
    if raw[:12] == b'\xabKTX 20\xbb\r\n\x1a\n':
        raise ValueError(KTX)
    return None


def textures(j):
    """A texture may name its picture only through the WebP extension."""
    for t in j.get('textures', []):
        more = t.get('extensions') or {}
        webp = (more.get('EXT_texture_webp') or {}).get('source')
        if webp is not None and 'source' not in t:
            t['source'] = webp


def pictures(j, b):
    """Every colour map as PNG or JPEG of a size we can work with. Other pictures stay untouched and unread."""
    images = j.get('images', [])
    used = colour_images(j)
    if None in used:
        require(not any('KHR_texture_basisu' in (t.get('extensions') or {}) for t in j.get('textures', [])), KTX)
        raise ValueError('a texture names no picture')
    require(len(used) <= MANY, 'this model uses more than %d colour pictures. Join its materials first' % MANY)
    views = j.get('bufferViews', [])
    whole = memoryview(b)        # nothing is copied to look at it
    sizes = {}
    for i in sorted(used):
        require(type(i) is int and 0 <= i < len(images), 'invalid index')
        img = images[i]
        require('uri' not in img, 'embed PNG or JPEG')
        k = img.get('bufferView')
        require(type(k) is int and 0 <= k < len(views), 'invalid index')
        start = views[k].get('byteOffset', 0)
        raw = whole[start:start + views[k]['byteLength']]
        form = kind(raw)
        require(form is not None, 'embed PNG or JPEG')
        try:
            with Image.open(io.BytesIO(raw), formats=[form]) as im:
                size = im.size
        except Image.DecompressionBombError as error:
            raise ValueError(LARGE) from error
        require(size[0] * size[1] <= HUGE, LARGE)
        sizes[i] = (form, size, raw)
    # All of them together stay inside one budget: the largest give way first.
    side = {i: max(s[1]) for i, s in sizes.items()}
    aim = {i: min(side[i], 8192) for i in sizes}

    def pixels():
        return sum(s[1][0] * s[1][1] * (aim[i] / side[i]) ** 2 for i, s in sizes.items())
    while pixels() > PIXELS:
        i = max(aim, key=lambda q: (aim[q], q))
        require(aim[i] > 256, 'texture pixel budget exceeded')
        aim[i] = max(aim[i] // 2, 256) if aim[i] <= SIDE else SIDE
    shrunk = 0
    more, end, done = [], len(b), {}
    for i, (form, size, raw) in sizes.items():
        img = images[i]
        if img['bufferView'] in done:        # two pictures out of the same bytes
            img.update(mimeType='image/png', bufferView=done[img['bufferView']])
            continue
        if form in ('PNG', 'JPEG') and aim[i] >= side[i]:
            img['mimeType'] = 'image/png' if form == 'PNG' else 'image/jpeg'
            continue
        with Image.open(io.BytesIO(raw), formats=[form]) as im:
            if aim[i] < side[i]:
                goal = tuple(max(1, round(v * aim[i] / side[i])) for v in size)
                im.draft('RGB', goal)
                im = im.convert('RGBA' if clear(im) else 'RGB').resize(goal, Image.Resampling.BOX)
                shrunk += 1
            else:
                im = im.convert('RGBA' if clear(im) else 'RGB')
            out = io.BytesIO()
            im.save(out, 'PNG', compress_level=1)
        data = out.getvalue()
        gap = -end % 4
        more += [b'\0' * gap, data]
        done[img['bufferView']] = len(views)
        img.update(mimeType='image/png', bufferView=len(views))
        views.append(dict(buffer=0, byteOffset=end + gap, byteLength=len(data)))
        end += gap + len(data)
    return b''.join([b, *more]) if more else b, shrunk


def clear(im):
    return im.mode in ('RGBA', 'LA', 'PA') or 'transparency' in im.info


def tidy(j, b):
    """Bring a parsed model into the form the rest of the reader expects."""
    textures(j)
    if len(j.get('buffers', [])) == 1 and 'uri' not in j['buffers'][0]:
        length = j['buffers'][0].get('byteLength')
        require(type(length) is int and 0 < length <= len(b) and len(b) - length <= 3, 'invalid byte length')
        for v in j.get('bufferViews', []):
            require(not (set(v.get('extensions') or {}) & PACKED and not v.get('buffer') == 0), COMPRESSED)
            a, n = v.get('byteOffset', 0), v.get('byteLength')
            require(v.get('buffer') == 0 and type(a) is type(n) is int and 0 <= a < a + n <= length, 'bad buffer view')
        b, shrunk = pictures(j, b)
        j['buffers'][0]['byteLength'] = len(b)
        if shrunk:
            print('Brought', shrunk, 'large colour maps down to what the atlas can hold.')
    return j, b
