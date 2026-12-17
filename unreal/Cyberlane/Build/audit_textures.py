#!/usr/bin/env python3
"""Texel density of every model a scene places, as the match camera sees it.

    audit_textures.py <scene.json> <models dir>[,<models dir>...] [out.json]

For each asset of the scene: the delivered images (size, which maps a material carries), how often it is placed and
at which scale, and the density of its base colour in texels per metre of placed surface (area weighted mean and the
share of the surface below 60 texels per metre). The match camera (distance 24 m, 35 degrees, 2560 lines) draws
about 169 pixels per metre at its focus; a surface far below that is drawn magnified and reads as soft.
Reads the delivered files only (GLB with WebP or PNG images); nothing is written but the report.
"""
import io
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image

CTYPE = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def read_glb(path):
    with open(path, "rb") as f:
        f.read(12)
        n, _ = struct.unpack("<I4s", f.read(8))
        doc = json.loads(f.read(n))
        n, _ = struct.unpack("<I4s", f.read(8))
        return doc, f.read(n)


def accessor(doc, data, i):
    a = doc["accessors"][i]
    v = doc["bufferViews"][a["bufferView"]]
    dt, n = np.dtype(CTYPE[a["componentType"]]), NCOMP[a["type"]]
    off = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = v.get("byteStride", 0)
    if stride and stride != dt.itemsize * n:
        raw = np.frombuffer(data, np.uint8, stride * (a["count"] - 1) + dt.itemsize * n, off)
        idx = (np.arange(a["count"])[:, None] * stride + np.arange(dt.itemsize * n)[None, :]).ravel()
        out = np.frombuffer(raw[idx].tobytes(), dt).reshape(a["count"], n)
    else:
        out = np.frombuffer(data, dt, a["count"] * n, off).reshape(a["count"], n)
    out = out.astype(np.float64)
    if a.get("normalized"):
        out /= float(np.iinfo(dt).max)
    return out


def node_matrix(n):
    if "matrix" in n:
        return np.array(n["matrix"], float).reshape(4, 4).T
    m = np.eye(4)
    s = n.get("scale", [1, 1, 1])
    q = n.get("rotation", [0, 0, 0, 1])
    x, y, z, w = q
    r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                  [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                  [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
    m[:3, :3] = r * np.array(s)[None, :]
    m[:3, 3] = n.get("translation", [0, 0, 0])
    return m


def image_size(doc, data, i):
    im = doc["images"][i]
    v = doc["bufferViews"][im["bufferView"]]
    raw = data[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]
    return Image.open(io.BytesIO(raw)).size, len(raw), im.get("mimeType", "")


def tex_image(doc, t):
    tex = doc["textures"][t["index"]]
    return tex.get("extensions", {}).get("EXT_texture_webp", {}).get("source", tex.get("source"))


def audit(path):
    doc, data = read_glb(path)
    images = [image_size(doc, data, i) for i in range(len(doc.get("images", [])))]
    mats = []
    for m in doc.get("materials", []):
        pbr = m.get("pbrMetallicRoughness", {})
        e = {"name": m.get("name"), "maps": {}}
        for key, t in (("base", pbr.get("baseColorTexture")), ("orm", pbr.get("metallicRoughnessTexture")),
                       ("normal", m.get("normalTexture")), ("emissive", m.get("emissiveTexture")),
                       ("occlusion", m.get("occlusionTexture"))):
            if t is not None:
                e["maps"][key] = list(images[tex_image(doc, t)][0])
        e["factors"] = {"rough": pbr.get("roughnessFactor", 1), "metal": pbr.get("metallicFactor", 1)}
        mats.append(e)
    world, texel, tris = [], [], 0
    lo, hi = np.full(3, np.inf), np.full(3, -np.inf)

    def visit(i, parent):
        nonlocal tris, lo, hi
        n = doc["nodes"][i]
        m = parent @ node_matrix(n)
        if "mesh" in n:
            for p in doc["meshes"][n["mesh"]]["primitives"]:
                pos = accessor(doc, data, p["attributes"]["POSITION"])
                pos = pos @ m[:3, :3].T + m[:3, 3]
                lo, hi = np.minimum(lo, pos.min(0)), np.maximum(hi, pos.max(0))
                idx = accessor(doc, data, p["indices"]).astype(np.int64).ravel() if "indices" in p else np.arange(len(pos))
                tri = idx.reshape(-1, 3)
                tris += len(tri)
                a = pos[tri]
                wa = 0.5 * np.linalg.norm(np.cross(a[:, 1] - a[:, 0], a[:, 2] - a[:, 0]), axis=1)
                size = None
                if "material" in p and "TEXCOORD_0" in p["attributes"]:
                    size = mats[p["material"]]["maps"].get("base")
                if size is None:
                    world.append(wa); texel.append(np.zeros(len(wa))); continue
                uv = accessor(doc, data, p["attributes"]["TEXCOORD_0"])[tri]
                d1, d2 = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]
                ua = 0.5 * np.abs(d1[:, 0] * d2[:, 1] - d1[:, 1] * d2[:, 0])
                world.append(wa); texel.append(ua * size[0] * size[1])
        for c in n.get("children", []):
            visit(c, m)

    for r in doc["scenes"][doc.get("scene", 0)]["nodes"]:
        visit(r, np.eye(4))
    w, t = np.concatenate(world), np.concatenate(texel)
    ok = w > 1e-12
    dens = np.sqrt(t[ok] / w[ok])   # texels per model unit, per triangle
    return {"images": [{"size": list(s), "bytes": b, "mime": mime} for s, b, mime in images], "materials": mats,
            "triangles": tris, "size": (hi - lo).round(3).tolist(), "area": float(w.sum()),
            "density_mean": float(math.sqrt(t.sum() / max(w.sum(), 1e-12))), "_w": w[ok], "_d": dens}


def main():
    scene = json.load(open(sys.argv[1]))
    # A file's key is its base name with '-' and '.' as '_' (import_world.py).
    files = {os.path.splitext(n)[0].replace("-", "_").replace(".", "_"): os.path.join(d, n)
             for d in sys.argv[2].split(",") for n in os.listdir(d) if n.endswith(".glb")}
    placed = {}
    for m in scene["meshes"]:
        a = np.array(m["matrix"], float).reshape(4, 4).T
        s = abs(np.linalg.det(a[:3, :3])) ** (1 / 3)
        placed.setdefault(m["asset"], []).append((s, a[0, 3], a[2, 3], a[1, 3]))
    report = {}
    for key in sorted(placed):
        path = files.get(key)
        if path is None:
            report[key] = {"missing": True, "count": len(placed[key])}; continue
        r = audit(path)
        scales = np.array([p[0] for p in placed[key]])
        s = float(np.median(scales))
        w, d = r.pop("_w"), r.pop("_d")
        d = d / s
        r.update({"count": len(placed[key]), "scale_median": round(s, 3), "scale_max": round(float(scales.max()), 3),
                  "placed_size": [round(v * s, 2) for v in r["size"]],
                  "texels_per_metre": round(r.pop("density_mean") / s, 1),
                  "texels_per_metre_at_max_scale": round(r["area"] and float(np.sqrt((d * d * w).sum() / w.sum())) * s / float(scales.max()), 1),
                  "share_below_60": round(float(w[d < 60].sum() / w.sum()), 3),
                  "share_below_30": round(float(w[d < 30].sum() / w.sum()), 3),
                  "untextured_share": round(float(w[d == 0].sum() / w.sum()), 3),
                  "places": [[round(p[1], 1), round(p[2], 1)] for p in placed[key][:400]]})
        report[key] = r
    if len(sys.argv) > 3:
        json.dump(report, open(sys.argv[3], "w"), indent=1)
    print("%-42s %5s %6s %-18s %7s %6s %6s  %s" % ("asset", "count", "scale", "placed size m", "tex/m", "<60", "<30", "base map / maps"))
    for key, r in sorted(report.items(), key=lambda kv: kv[1].get("texels_per_metre", 0)):
        if r.get("missing"):
            print("%-42s %5d  MISSING FILE" % (key, r["count"])); continue
        maps = sorted({k for m in r["materials"] for k in m["maps"]})
        base = sorted({"x".join(map(str, m["maps"]["base"])) for m in r["materials"] if "base" in m["maps"]})
        print("%-42s %5d %6.2f %-18s %7.1f %6.2f %6.2f  %s %s" % (key, r["count"], r["scale_median"], "x".join("%.1f" % v for v in r["placed_size"]),
              r["texels_per_metre"], r["share_below_60"], r["share_below_30"], ",".join(base), "+".join(maps)))


main()
