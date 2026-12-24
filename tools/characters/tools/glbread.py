"""Minimal glb accessor reader (numpy), used to compare our decode with SixNG's export."""
import json, struct
import numpy as np
CT = {5120: 'i1', 5121: 'u1', 5122: '<i2', 5123: '<u2', 5125: '<u4', 5126: '<f4'}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}


def load(path):
    b = open(path, 'rb').read()
    assert b[:4] == b'glTF'
    off = 12
    js = bin_ = None
    while off < len(b):
        ln, ty = struct.unpack_from('<II', b, off)
        chunk = b[off + 8: off + 8 + ln]
        if ty == 0x4E4F534A:
            js = json.loads(chunk)
        elif ty == 0x004E4942:
            bin_ = chunk
        off += 8 + ln
    return js, bin_


def accessor(js, bin_, i):
    a = js['accessors'][i]
    bv = js['bufferViews'][a['bufferView']]
    dt = np.dtype(CT[a['componentType']])
    n = NC[a['type']]
    stride = bv.get('byteStride', dt.itemsize * n)
    start = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
    out = np.lib.stride_tricks.as_strided(np.frombuffer(bin_, dtype=dt, offset=start, count=(a['count'] - 1) * stride // dt.itemsize + n),
                                          shape=(a['count'], n), strides=(stride, dt.itemsize)).copy()
    if a.get('normalized') and dt.kind in 'ui':
        out = out.astype(np.float32) / np.iinfo(dt).max
    return out
