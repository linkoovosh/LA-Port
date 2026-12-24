"""Prepare a rest-pose GLB for offline fitting. Requires NumPy and SciPy."""
import argparse
import json
from pathlib import Path
import struct


def check(ok, message):
    if not ok:
        raise ValueError(message)


def read(path):
    size = path.stat().st_size
    check(28 <= size <= 256 << 20, "Expected a GLB up to 256 MiB")
    data = path.read_bytes()
    magic, version, length, count, tag = struct.unpack_from("<4sIII4s", data)
    check((magic, version, length, tag) == (b"glTF", 2, size, b"JSON")
          and count <= 16 << 20 and count + 28 <= size, "Invalid GLB header")
    doc = json.loads(data[20:20+count])
    if count % 4 and data[24+count:28+count] != b"BIN\0":
        count += -count % 4  # Some exporters pad the description without counting it.
    length, tag = struct.unpack_from("<I4s", data, 20+count)
    check(tag == b"BIN\0" and 0 <= size-count-28-length <= 3, "Invalid binary chunk")
    check(len(doc["buffers"]) == 1 and "uri" not in doc["buffers"][0]
          and 0 <= length-doc["buffers"][0]["byteLength"] <= 3
          and all("uri" not in x for x in doc.get("images", [])), "Use embedded resources")
    return doc, bytearray(data[28+count:28+count+length])


def transform(node):
    import numpy as np
    from scipy.spatial.transform import Rotation

    check("matrix" not in node, "Use translation, rotation and scale for attachments")
    q = np.asarray(node.get("rotation", [0, 0, 0, 1]), float)
    t = np.asarray(node.get("translation", [0, 0, 0]), float)
    s = np.asarray(node.get("scale", [1, 1, 1]), float)
    check(q.shape == (4,) and t.shape == s.shape == (3,) and np.all(s > 0)
          and abs(np.linalg.norm(q)-1) < .001, "Invalid attachment transform")
    matrix = np.eye(4)
    matrix[:3, :3] = Rotation.from_quat(q).as_matrix() @ np.diag(s)
    matrix[:3, 3] = t
    check(np.isfinite(matrix).all(), "Invalid attachment position")
    return matrix


def prepare(doc, data):
    """Handle one humanoid with optional rigid headwear, cape and hand slots."""
    import numpy as np

    nodes = doc["nodes"]
    check(len(doc["scenes"]) == len(doc["skins"]) == 1 and len(nodes) <= 8192,
          "Expected one scene and one skeleton")
    skin = doc["skins"][0]
    joints = skin["joints"]
    check(16 <= len(joints) < 512 and len(set(joints)) == len(joints)
          and all(type(i) is int and 0 <= i < len(nodes) for i in joints), "Invalid joints")
    parents = {}
    for i, node in enumerate(nodes):
        for child in node.get("children", []):
            check(type(child) is int and 0 <= child < len(nodes) and child not in parents,
                  "Invalid node hierarchy")
            parents[child] = i
    roots = doc["scenes"][0]["nodes"]
    todo = list(roots)
    seen = set()
    while todo:
        i = todo.pop()
        check(type(i) is int and 0 <= i < len(nodes) and i not in seen, "Invalid scene graph")
        seen.add(i)
        todo.extend(nodes[i].get("children", []))
    check(set(joints) <= seen, "Disconnected skeleton")
    labels = [nodes[i].get("name", "").lower() for i in joints]
    check(labels.count("head") == labels.count("chest") == 1, "Expected unique head and chest")
    head, chest = (joints[labels.index(k)] for k in ("head", "chest"))
    report = {"neck_added": False, "attached": [], "omitted_hand_props": []}

    def append(array, kind, component):
        raw = array.tobytes()
        check(len(data)+len(raw) <= 256 << 20, "Output exceeds 256 MiB")
        doc["bufferViews"].append(dict(buffer=0, byteOffset=len(data), byteLength=len(raw)))
        data.extend(raw)
        data.extend(b"\0" * (-len(data) % 4))
        doc["accessors"].append(dict(bufferView=len(doc["bufferViews"])-1, componentType=component,
                                     type=kind, count=len(array)))
        return len(doc["accessors"])-1

    if parents.get(head) == chest and not any("neck" in x for x in labels):
        # Split the chest-to-head transform. The original joints and weights keep their indices.
        acc = doc["accessors"][skin["inverseBindMatrices"]]
        view = doc["bufferViews"][acc["bufferView"]]
        offset = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
        check(acc["componentType"] == 5126 and acc["type"] == "MAT4" and "sparse" not in acc
              and acc["count"] == len(joints) and view.get("byteStride", 64) == 64
              and 0 <= acc.get("byteOffset", 0) <= view["byteLength"]-64*len(joints)
              and 0 <= offset <= len(data)-64*len(joints), "Unsupported bind matrices")
        inv = np.frombuffer(data, dtype="<f4", count=len(joints)*16, offset=offset).copy().reshape(-1, 4, 4)
        relative = transform(nodes[head])
        chest_inv = inv[labels.index("chest")].T
        check(np.allclose(relative @ inv[labels.index("head")].T, chest_inv, atol=1e-4),
              "Head is outside the bind pose")
        delta = relative[:3, 3] * .65
        check(np.linalg.norm(delta) > 1e-5, "Head and chest overlap")
        neck_inv = np.eye(4)
        neck_inv[:3, 3] = -delta
        extra = (neck_inv @ chest_inv).T
        skin["inverseBindMatrices"] = append(np.vstack([inv, extra[None]]).astype("<f4"), "MAT4", 5126)
        nodes[chest]["children"][nodes[chest]["children"].index(head)] = len(nodes)
        joints.append(len(nodes))
        nodes.append(dict(name="Neck", translation=delta.tolist(), children=[head]))
        nodes[head]["translation"] = (relative[:3, 3]-delta).tolist()
        report["neck_added"] = True

    for i in sorted(seen):
        node = nodes[i]
        if "mesh" not in node or "skin" in node:
            continue
        parent = parents.get(i)
        check(parent in joints and not node.get("children"), "Unbound mesh outside a joint")
        name = node.get("name", str(i))
        anchor = nodes[parent].get("name", "").lower()
        nodes[parent]["children"].remove(i)
        if not nodes[parent]["children"]:
            del nodes[parent]["children"]
        if anchor in {"handslot.l", "handslot.r"}:
            report["omitted_hand_props"].append(name)
            continue
        check(parent in (head, chest), "Unsupported rigid attachment")
        check(sum(n.get("mesh") == node["mesh"] for n in nodes) == 1, "Shared rigid mesh")
        # A single-joint skin preserves the attachment's original joint-local transform.
        matrix = transform(node).T[None].astype("<f4")
        check(len(doc["skins"]) < 64, "Too many attachments")
        node["skin"] = len(doc["skins"])
        doc["skins"].append(dict(joints=[parent], inverseBindMatrices=append(matrix, "MAT4", 5126)))
        for key in ("rotation", "translation", "scale"):
            node.pop(key, None)
        roots.append(i)
        for primitive in doc["meshes"][node["mesh"]]["primitives"]:
            attrs = primitive["attributes"]
            check(not any(k.startswith(("JOINTS_", "WEIGHTS_")) for k in attrs), "Partial skin")
            n = doc["accessors"][attrs["POSITION"]]["count"]
            check(type(n) is int and 0 < n <= 196605, "Invalid vertex count")
            attrs["JOINTS_0"] = append(np.zeros((n, 4), "u1"), "VEC4", 5121)
            weights = np.zeros((n, 4), "<f4")
            weights[:, 0] = 1
            attrs["WEIGHTS_0"] = append(weights, "VEC4", 5126)
        report["attached"].append(name)
    doc.pop("animations", None)
    doc["buffers"][0]["byteLength"] = len(data)
    return report


def write(dest, doc, data):
    meta = json.dumps(doc, separators=(",", ":"), allow_nan=False).encode()
    meta += b" " * (-len(meta) % 4)
    size = 28+len(meta)+len(data)
    check(len(meta) <= 16 << 20 and size <= 256 << 20, "Prepared model too large")
    with dest.open("xb") as output:
        output.write(struct.pack("<4sIII4s", b"glTF", 2, size, len(meta), b"JSON"))
        output.write(meta)
        output.write(struct.pack("<I4s", len(data), b"BIN\0"))
        output.write(data)


def convert(source, dest):
    doc, data = read(source)
    report = prepare(doc, data)
    write(dest, doc, data)
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("dest", type=Path)
    args = parser.parse_args()
    try:
        print(json.dumps(convert(args.source, args.dest)))
    except (ValueError, OSError, TypeError, KeyError, IndexError, AttributeError, struct.error) as error:
        parser.error(str(error))
