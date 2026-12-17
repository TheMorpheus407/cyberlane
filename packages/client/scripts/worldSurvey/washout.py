"""How washed out each building reads at the match camera, against its delivered texture.

For every building whose street front faces the camera and lies whole in an audit still (look.ts LOOK_STOPS=audit),
the front's screen pixels are compared with the building's delivered base colour atlas, resampled to the same number
of pixels (what a perfect pipeline could show there): luminance contrast (standard deviation), fine detail (mean
absolute Laplacian) and saturation. What each stage of the pipeline does to that front is read from its shader at
that place: the vision fog (unseen bank, 28 % veil), the grade's toe (darks times 0.68), bloom (share of the front
above display white), the cel ramp (front in the key light's shadow tone or lit), mip selection (texels per screen
pixel of the drawn atlas) and the render scale (pixel ratio 1 at the high tier).

  python3 -I washout.py <asset directory> <stills dir of a map> <its boxes.json from report.ts --boxes> [<stills> <boxes> ...] > table.md
"""
import io
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

W, H, FOV, PITCH, ZOOM = 1920, 1080, math.radians(35), math.radians(52), 24
# The key light (toon.ts toonLight: direction towards it, the cel ramp's first threshold).
KEY = np.array([-0.68, 0.58, 0.45])
KEY /= np.linalg.norm(KEY)
TH1 = 0.2


def camera(fx, fz):
    eye = np.array([fx, math.sin(PITCH) * ZOOM, fz + math.cos(PITCH) * ZOOM])
    f = np.array([fx, 0, fz]) - eye
    f /= np.linalg.norm(f)
    r = np.cross(f, [0, 1, 0])
    r /= np.linalg.norm(r)
    u = np.cross(r, f)
    k = (H / 2) / math.tan(FOV / 2)

    def project(p):
        v = np.asarray(p) - eye
        z = v @ f
        return (W / 2 + (v @ r) / z * k, H / 2 - (v @ u) / z * k)
    return project


def front(b):
    """Corners of the street front (local +Z) in world x, y, z."""
    c, s = math.cos(b["yaw"]), math.sin(b["yaw"])
    out = []
    for lx, y in ((-1, b["bottom"]), (1, b["bottom"]), (1, b["top"]), (-1, b["top"])):
        x, z = lx * b["halfWidth"], b["halfDepth"]
        out.append((b["x"] + x * c + z * s, y, b["y"] - x * s + z * c))
    return out


def atlas(path):
    data = path.read_bytes()
    n = struct.unpack("<I", data[12:16])[0]
    gltf = json.loads(data[20:20 + n])
    binary = data[20 + n + 8:]
    tex = gltf["materials"][0]["pbrMetallicRoughness"]["baseColorTexture"]["index"]
    t = gltf["textures"][tex]
    source = t.get("source", t.get("extensions", {}).get("EXT_texture_webp", {}).get("source"))
    view = gltf["bufferViews"][gltf["images"][source]["bufferView"]]
    start = view.get("byteOffset", 0)
    return Image.open(io.BytesIO(binary[start:start + view["byteLength"]])).convert("RGB")


def measures(rgb):
    a = np.asarray(rgb, dtype=np.float32) / 255
    lum = a @ np.array([0.2126, 0.7152, 0.0722])
    lap = np.abs(4 * lum[1:-1, 1:-1] - lum[:-2, 1:-1] - lum[2:, 1:-1] - lum[1:-1, :-2] - lum[1:-1, 2:])
    mx, mn = a.max(2), a.min(2)
    sat = np.where(mx > 0.02, (mx - mn) / np.maximum(mx, 1e-4), 0)
    return lum, lap, sat


def main():
    art, maps = Path(sys.argv[1]), [(Path(a), json.loads(Path(b).read_text())) for a, b in zip(sys.argv[2::2], sys.argv[3::2])]
    best = {}
    for stills, boxes, route in ((s, b, r) for s, b in maps for r in json.loads((s / "routes.json").read_text())):
        for i, (fx, fz) in enumerate(route["poses"]):
            shot = stills / f"{route['name']}-{ZOOM}" / f"{i:04d}.png"
            if not shot.exists():
                continue
            project = camera(fx, fz)
            for b in boxes:
                normal = np.array([math.sin(b["yaw"]), 0, math.cos(b["yaw"])])
                if normal[2] < 0.5:
                    continue
                pts = [project(p) for p in front(b)]
                xs, ys = [p[0] for p in pts], [p[1] for p in pts]
                whole = (max(xs) - min(xs)) * (max(ys) - min(ys))
                # At least half of a front in frame; the part in frame is measured.
                clipped = [(max(8, min(xs)), max(8, min(ys))), (min(W - 8, max(xs)), min(H - 8, max(ys)))]
                area = max(0, clipped[1][0] - clipped[0][0]) * max(0, clipped[1][1] - clipped[0][1])
                key = (b["name"], f"{stills.name} {b['x']:.0f},{b['y']:.0f}")
                if area > 2500 and area > 0.5 * whole and area > best.get(key, (0,))[0]:
                    best[key] = (area, shot, clipped, b, normal)
    rows = []
    textures = {}
    for (name, at), (area, shot, clipped, b, normal) in best.items():
        crop = Image.open(shot).convert("RGB").crop(tuple(int(v) for v in (*clipped[0], *clipped[1])))
        lum, lap, sat = measures(crop)
        if b["model"] not in textures:
            textures[b["model"]] = atlas(art / b["model"])
        tex = textures[b["model"]]
        # The front's share of the atlas, taken as its share of the box's surface.
        w, d, h = 2 * b["halfWidth"], 2 * b["halfDepth"], b["top"] - b["bottom"]
        share = w * h / (2 * (w * h + d * h + w * d))
        k = math.sqrt(crop.width * crop.height / (tex.width * tex.height * share))
        small = tex.resize((max(8, int(tex.width * k)), max(8, int(tex.height * k))), Image.LANCZOS)
        tl, tlap, tsat = measures(small)
        mean, tmean = float(lum.mean()), float(tl.mean())
        linear = ((mean + 0.055) / 1.055) ** 2.4
        t = min(1.0, linear / 0.22)
        rows.append({
            "name": name, "at": at, "shot": f"{shot.parent.name}/{shot.name}",
            "detail": (float(lap.mean()) / max(1e-4, mean)) / max(1e-4, float(tlap.mean()) / max(1e-4, tmean)),
            "contrast": (float(lum.std()) / max(1e-4, mean)) / max(1e-4, float(tl.std()) / max(1e-4, tmean)),
            "colour": float(sat.mean()) / max(1e-4, float(tsat.mean())),
            "light": mean / max(1e-4, tmean), "toe": 0.68 + 0.5 * t * t * (3 - 2 * t),
            "bloom": float((lum > 0.9).mean()), "texels": 1 / k, "lit": float(normal @ KEY) > TH1, "lower": b["bottom"] < 0,
        })
    # One row per kind: its worst front, with the median of all its fronts.
    kinds = {}
    for r in rows:
        kinds.setdefault(r["name"], []).append(r)
    rows = []
    for name, fronts in kinds.items():
        worst = min(fronts, key=lambda r: r["detail"])
        worst["median"] = float(np.median([r["detail"] for r in fronts]))
        worst["count"] = len(fronts)
        rows.append(worst)
    rows.sort(key=lambda r: r["detail"])
    print("| Building, worst front (map x,y) | Still | Fine detail kept (median, fronts) | Contrast kept | Colour kept | "
          "Light (screen/atlas) | Grade toe | Cel ramp | Bloom share | Texels/px | What takes it |")
    print("|---|---|---|---|---|---|---|---|---|---|---|")
    for r in rows:
        causes = []
        if r["texels"] > 2:
            causes.append(f"mip: {r['texels']:.0f} texels per pixel average away")
        if r["lower"]:
            causes.append("lower-city mist")
        if r["light"] < 0.6:
            causes.append(f"dark: grade toe ×{r['toe']:.2f}" + (", cel shadow tone" if not r["lit"] else ""))
        if r["bloom"] > 0.05:
            causes.append("bloom")
        causes.append("fog veil")
        print(f"| {r['name']} ({r['at']}) | {r['shot']} | {r['detail']:.2f} ({r['median']:.2f}, {r['count']}) | {r['contrast']:.2f} | {r['colour']:.2f} | "
              f"{r['light']:.2f} | ×{r['toe']:.2f} | {'lit' if r['lit'] else 'shadow'} | {r['bloom']:.2f} | {r['texels']:.1f} | "
              f"{', '.join(causes)} |")


main()
