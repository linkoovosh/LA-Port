"""Offline tests with a synthetic rig, no downloaded models or game files."""
from pathlib import Path
import json
import struct
import sys
import tempfile

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from prepare_character import read, convert


def sample(path, parent="head", split=False):
    nodes = [{"name": f"joint{i}"} for i in range(16)]
    nodes[0] = {"name": "chest", "children": list(range(1, 16))}
    nodes[1] = {"name": "head", "translation": [0, 1, 0], "children": [16]}
    nodes[2] = {"name": "handslot.l", "children": [17]}
    nodes += [{"name": "cap", "mesh": 0, "translation": [0, .25, 0]},
              {"name": "book", "mesh": 1}, {"mesh": 2, "skin": 0}]
    if parent != "head":
        nodes[1].pop("children")
        nodes[3]["children"] = [16]
    matrices = np.repeat(np.eye(4, dtype="<f4")[None], 16, axis=0)
    matrices[1, 3, 1] = -1 if not split else -2
    buf = matrices.tobytes()+bytes(36)
    doc = dict(asset=dict(version="2.0"), scenes=[dict(nodes=[0, 18])], nodes=nodes,
               skins=[dict(joints=list(range(16)), inverseBindMatrices=0)],
               buffers=[dict(byteLength=len(buf))],
               bufferViews=[dict(buffer=0, byteLength=1024), dict(buffer=0, byteOffset=1024, byteLength=36)],
               accessors=[dict(bufferView=0, type="MAT4", count=16, componentType=5126),
                          dict(bufferView=1, type="VEC3", count=3, componentType=5126)],
               meshes=[dict(primitives=[dict(attributes=dict(POSITION=1))]) for _ in range(3)])
    meta = json.dumps(doc).encode()
    meta += b" " * (-len(meta) % 4)
    path.write_bytes(struct.pack("<4sIII4s", b"glTF", 2, 28+len(meta)+len(buf), len(meta), b"JSON")
                     + meta + struct.pack("<I4s", len(buf), b"BIN\0") + buf)


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    src, dst = root/"input.glb", root/"rest.glb"
    sample(src)
    original = src.read_bytes()
    result = convert(src, dst)
    assert result == dict(neck_added=True, attached=["cap"], omitted_hand_props=["book"])
    assert original == src.read_bytes()
    j, b = read(dst)
    neck = j["skins"][0]["joints"][-1]
    assert j["nodes"][neck]["children"] == [1] and neck in j["nodes"][0]["children"]
    assert j["nodes"][neck]["translation"][1] + j["nodes"][1]["translation"][1] == 1
    assert j["skins"][1]["joints"] == [1] and j["nodes"][16]["skin"] == 1
    assert 16 in j["scenes"][0]["nodes"] and "children" not in j["nodes"][2]
    attrs = j["meshes"][0]["primitives"][0]["attributes"]
    view = j["bufferViews"][j["accessors"][attrs["WEIGHTS_0"]]["bufferView"]]
    weights = np.frombuffer(b, "<f4", 12, view["byteOffset"]).reshape(-1, 4)
    assert np.all(weights == [1, 0, 0, 0])
    for args in ({"split": True}, {"parent": "other"}):
        bad = root/("bad-"+next(iter(args))+".glb")
        sample(bad, **args)
        try:
            convert(bad, root/"bad-output.glb")
        except ValueError:
            assert not (root/"bad-output.glb").exists()
        else:
            raise AssertionError("bad model accepted")
    try:
        convert(src, src)
    except FileExistsError:
        assert src.read_bytes() == original
    else:
        raise AssertionError("overwrote source")
    print("PASS neck transform, cap binding, hand props, incompatible inputs and source protection")
