#!/usr/bin/env python3
"""Where the delivered clips put the body against the floor and across a loop's seam, measured on the file itself.

    clip_ground.py <model.glb> [...]          (needs numpy; reads nothing but the files)

Skins every mesh of the file at each clip's key times (linear blend skinning, as glTF defines it) and prints per
clip: the lowest point of the body over the clip (below zero it is in the floor, above it floats; a body that
leaves the floor on purpose, a leap, shows as a high maximum of the lowest point while its minimum stays at the
floor), and for the clips that loop how far the last frame's vertices are from the first frame's. What this prints
is the file's own: the engine plays the same within 2 mm (import_figures.py), so a clip named here is wrong, if it
is, as delivered.
"""
import json
import struct
import sys

import numpy as np

LOOPS = ("idle", "run", "move", "channel", "stun", "uplink")
TYPES = {5126: "<f4", 5123: "<u2", 5121: "u1", 5125: "<u4", 5120: "i1", 5122: "<i2"}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def read_glb(path):
    with open(path, "rb") as f:
        f.read(12)
        n, _ = struct.unpack("<I4s", f.read(8))
        doc = json.loads(f.read(n))
        n, _ = struct.unpack("<I4s", f.read(8))
        return doc, f.read(n)


def accessor(doc, blob, index):
    a = doc["accessors"][index]
    view = doc["bufferViews"][a["bufferView"]]
    width, dtype = WIDTH[a["type"]], np.dtype(TYPES[a["componentType"]])
    offset = view.get("byteOffset", 0) + a.get("byteOffset", 0)
    item = dtype.itemsize * width
    stride = view.get("byteStride", 0) or item
    raw = np.frombuffer(blob, dtype="u1", count=stride * (a["count"] - 1) + item, offset=offset)
    index = (np.arange(a["count"])[:, None] * stride + np.arange(item)[None, :]).ravel()
    values = np.frombuffer(raw[index].tobytes(), dtype=dtype).reshape(a["count"], width).astype(np.float64)
    if a.get("normalized"):
        values /= np.iinfo(dtype).max
    return values


def quat_matrices(q):
    q = q / np.linalg.norm(q, axis=-1, keepdims=True)
    x, y, z, w = q[..., 0], q[..., 1], q[..., 2], q[..., 3]
    m = np.empty(q.shape[:-1] + (3, 3))
    m[..., 0, 0], m[..., 0, 1], m[..., 0, 2] = 1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)
    m[..., 1, 0], m[..., 1, 1], m[..., 1, 2] = 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)
    m[..., 2, 0], m[..., 2, 1], m[..., 2, 2] = 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)
    return m


def sample(times, values, at, rotation):
    k = np.clip(np.searchsorted(times, at, side="right") - 1, 0, len(times) - 2) if len(times) > 1 else np.zeros(len(at), int)
    if len(times) == 1:
        return np.repeat(values[:1], len(at), axis=0)
    f = np.clip((at - times[k]) / np.maximum(times[k + 1] - times[k], 1e-9), 0, 1)[:, None]
    a, b = values[k], values[k + 1]
    if rotation:
        b = np.where((a * b).sum(1, keepdims=True) < 0, -b, b)
    return a + (b - a) * f


def main(path):
    doc, blob = read_glb(path)
    nodes = doc["nodes"]
    parent = {c: i for i, n in enumerate(nodes) for c in n.get("children", [])}
    order, stack = [], list(doc["scenes"][doc.get("scene", 0)]["nodes"])
    while stack:
        i = stack.pop()
        order.append(i)
        stack.extend(nodes[i].get("children", []))
    pieces = []
    for node in nodes:
        if "skin" not in node or "mesh" not in node:
            continue
        skin = doc["skins"][node["skin"]]
        inverse = accessor(doc, blob, skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)
        for primitive in doc["meshes"][node["mesh"]]["primitives"]:
            at = primitive["attributes"]
            if "JOINTS_0" not in at:
                continue
            position = accessor(doc, blob, at["POSITION"])
            position = np.concatenate([position, np.ones((len(position), 1))], 1)
            pieces.append((skin["joints"], inverse, position, accessor(doc, blob, at["JOINTS_0"]).astype(int), accessor(doc, blob, at["WEIGHTS_0"])))
    print("== %s" % path)
    for animation in doc.get("animations", []):
        tracks, end = {}, 0.0
        for channel in animation["channels"]:
            s = animation["samplers"][channel["sampler"]]
            times = accessor(doc, blob, s["input"])[:, 0]
            values = accessor(doc, blob, s["output"])[:len(times)]
            tracks[(channel["target"]["node"], channel["target"]["path"])] = (times, values)
            end = max(end, times[-1])
        at = np.linspace(0.0, end, max(2, int(round(end * 30)) + 1))
        world = {}
        for i in order:
            node = nodes[i]
            local = np.tile(np.eye(4), (len(at), 1, 1))
            if "matrix" in node:
                local[:] = np.array(node["matrix"], float).reshape(4, 4).T
            else:
                t = sample(*tracks[(i, "translation")], at, False) if (i, "translation") in tracks else np.tile(node.get("translation", (0, 0, 0)), (len(at), 1))
                q = sample(*tracks[(i, "rotation")], at, True) if (i, "rotation") in tracks else np.tile(node.get("rotation", (0, 0, 0, 1)), (len(at), 1))
                s = sample(*tracks[(i, "scale")], at, False) if (i, "scale") in tracks else np.tile(node.get("scale", (1, 1, 1)), (len(at), 1))
                local[:, :3, :3] = quat_matrices(np.asarray(q, float)) * np.asarray(s, float)[:, None, :]
                local[:, :3, 3] = t
            world[i] = world[parent[i]] @ local if i in parent else local
        lowest = np.full(len(at), np.inf)
        seam = 0.0
        for joints, inverse, position, index, weight in pieces:
            skinning = np.stack([world[j] for j in joints], 1) @ inverse[None]      # time, joint, 4, 4
            for k in (range(len(at))):
                m = (skinning[k][index] * weight[:, :, None, None]).sum(1)          # vertex, 4, 4
                placed = np.einsum("vij,vj->vi", m, position)[:, :3]
                # a joint scaled to nothing takes its vertices to one point: they are put away, not part of the body
                lowest[k] = min(lowest[k], placed[:, 1].min())
                if k == 0:
                    first = placed
            seam = max(seam, float(np.linalg.norm(placed - first, axis=1).max()))
        name = animation.get("name", "")
        loops = name in LOOPS
        note = []
        if lowest.min() < -0.03:
            note.append("IN THE FLOOR by %.0f cm at %.2f s" % (-lowest.min() * 100, at[lowest.argmin()]))
        if lowest.min() > 0.03:
            note.append("NEVER TOUCHES: at least %.0f cm above the floor" % (lowest.min() * 100))
        if lowest[-1] > 0.05:
            note.append("ENDS %.0f cm above the floor" % (lowest[-1] * 100))
        if loops and seam > 0.01:
            note.append("SEAM %.1f cm" % (seam * 100))
        print("  %-16s %.3f s  lowest point %+.3f .. %+.3f m (ends %+.3f)%s%s" % (
            name, end, lowest.min(), lowest.max(), lowest[-1], "  loop seam %.1f cm" % (seam * 100) if loops else "", "   <-- " + "; ".join(note) if note else ""))


if __name__ == "__main__":
    for p in sys.argv[1:]:
        main(p)
