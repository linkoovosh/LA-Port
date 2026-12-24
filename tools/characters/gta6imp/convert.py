import numpy as np
def _joint_ids(G, slot):
    fmt, b = G['raw'][slot]
    nv = G['nv']
    if fmt == 0x25:
        return np.frombuffer(b, 'u1').reshape(nv, 4).astype(np.int64), None
    if fmt == 0x8C:
        w = np.frombuffer(b, '<u4').reshape(nv, 4)
        return (w & 0x0FFF).astype(np.int64), w
    return None, None
