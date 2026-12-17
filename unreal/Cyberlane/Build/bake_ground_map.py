#!/usr/bin/env python3
"""Bakes what the ground's material needs to know about a map into two textures (M_Ground in make_materials.py).

    bake_ground_map.py <content/maps/<id>.json> <art/models/structures_table.json> <out dir>

The walkable area is the map's own union of capsules and discs; nothing here changes it. From it and from the
map's lanes, bases, structures and camps the script paints, at 17 texels per metre over the whole map:

  T_GroundDist_<id>.png   16 bit grey: distance to the kerb, 0.5 = on it, above = inside the walkable area, +-8 m
  T_GroundPaint_<id>.png  R: road markings as a distance field (0.5 = edge of the paint, +-0.5 m)
                          G: 1 where the marking belongs to a team (base rings, tower range), 0 for road paint
                          B: wear (the lane's trodden middle, stains)
                          A: how deep water stands (0.5 = the shoreline; gutters, the lanes' ruts, low spots)

The material turns these into kerb strips, paved borders, an asphalt middle, painted lines, puddles in the
gutters: structure at the scale the match camera shows (one figure is 1 m wide in a frame 36 m wide).
"""
import json
import sys

import numpy as np
from PIL import Image

map_path, table_path, out = sys.argv[1:4]
m = json.load(open(map_path))
table = json.load(open(table_path))
PX = 4096
W, H = m["width"], m["height"]
PY = int(round(PX * H / W))
rng = np.random.default_rng(7)
xs = (np.arange(PX, dtype=np.float32) + 0.5) * (W / PX)
ys = (np.arange(PY, dtype=np.float32) + 0.5) * (H / PY)
X, Y = np.meshgrid(xs, ys)


def window(x0, y0, x1, y1, pad):
    """Slices of the texture around a box in metres."""
    a = max(0, int((min(x0, x1) - pad) * PX / W)), min(PX, int((max(x0, x1) + pad) * PX / W) + 1)
    b = max(0, int((min(y0, y1) - pad) * PY / H)), min(PY, int((max(y0, y1) + pad) * PY / H) + 1)
    return slice(b[0], b[1]), slice(a[0], a[1])


def segment_distance(sl, ax, ay, bx, by):
    """Distance to a segment and the position along it (metres)."""
    px, py = X[sl] - ax, Y[sl] - ay
    dx, dy = bx - ax, by - ay
    length = max(1e-6, float(np.hypot(dx, dy)))
    t = np.clip((px * dx + py * dy) / (length * length), 0, 1)
    return np.hypot(px - t * dx, py - t * dy), t * length


# ---- distance to the kerb (positive inside the walkable area) --------------------------------------------------
REACH = 8.0
inside = np.full((PY, PX), -REACH, np.float32)
for s in m["walkable"]:
    if s["shape"] == "capsule":
        sl = window(s["ax"], s["ay"], s["bx"], s["by"], s["r"] + REACH)
        d, _ = segment_distance(sl, s["ax"], s["ay"], s["bx"], s["by"])
    else:
        sl = window(s["x"], s["y"], s["x"], s["y"], s["r"] + REACH)
        d = np.hypot(X[sl] - s["x"], Y[sl] - s["y"])
    inside[sl] = np.maximum(inside[sl], s["r"] - d)
inside = np.clip(inside, -REACH, REACH)
dist16 = np.round((inside / REACH * 0.5 + 0.5) * 65535).astype(np.uint16)
Image.fromarray(dist16).save(f"{out}/T_GroundDist_{m['id']}.png")

# ---- markings ---------------------------------------------------------------------------------------------------
paint = np.full((PY, PX), -0.5, np.float32)   # signed distance to paint, positive inside
team = np.zeros((PY, PX), np.float32)


def stamp(sl, sd, is_team=False):
    better = sd > paint[sl]
    paint[sl] = np.where(better, sd, paint[sl])
    if is_team:
        team[sl] = np.where(better & (sd > -0.25), 1.0, team[sl])
    else:
        team[sl] = np.where(better & (sd > -0.25), 0.0, team[sl])


def ring(x, y, radius, half, is_team=False, dash=0.0, gap=0.0):
    sl = window(x, y, x, y, radius + 1)
    r = np.hypot(X[sl] - x, Y[sl] - y)
    sd = half - np.abs(r - radius)
    if dash:
        along = (np.arctan2(Y[sl] - y, X[sl] - x) + np.pi) * radius
        period = 2 * np.pi * radius / max(1, round(2 * np.pi * radius / (dash + gap)))
        sd = np.minimum(sd, dash * period / (dash + gap) / 2 - np.abs((along % period) - period / 2))
    stamp(sl, sd, is_team)


def line(ax, ay, bx, by, half, dash=0.0, gap=0.0, offset=0.0, is_team=False):
    sl = window(ax, ay, bx, by, 1)
    d, along = segment_distance(sl, ax, ay, bx, by)
    sd = half - d
    if dash:
        period = dash + gap
        sd = np.minimum(sd, dash / 2 - np.abs(((along + offset) % period) - period / 2))
    stamp(sl, sd, is_team)


# The lanes' middle: a broken double line, as on a road that was one before the district closed it to traffic.
for lane in m["lanes"]:
    run = 0.0
    points = lane["waypoints"]
    for a, b in zip(points, points[1:]):
        dx, dy = b["x"] - a["x"], b["y"] - a["y"]
        length = float(np.hypot(dx, dy))
        nx, ny = -dy / length, dx / length
        for side in (-0.16, 0.16):
            line(a["x"] + nx * side, a["y"] + ny * side, b["x"] + nx * side, b["y"] + ny * side, 0.05, dash=2.4, gap=3.6, offset=run)
        run += length
# Each structure's range as a thin ring in its team's colour, and a bold inner ring at its foot.
ranges = {"outer": "node", "middle": "node", "gate": "gate", "core": "core"}
for s in m["structures"]:
    entry = table.get(ranges[s["kind"]], {})
    reach = float(entry.get("range", 8.0))
    ring(s["x"], s["y"], reach, 0.07, True, dash=1.4, gap=1.0)
    ring(s["x"], s["y"], float(entry.get("radius", 1.5)) + 0.55, 0.10, True)
# The bases: rim ring, spawn pads, spokes from the Core.
for base in m["bases"]:
    ring(base["x"], base["y"], base["r"] - 1.1, 0.08, True)
    for p in base["spawns"]:
        ring(p["x"], p["y"], 1.05, 0.07, True)
    # The home area (healing, shop, sortie) behind the Core: a bold ring on its edge, a broken one inside it and
    # short spokes pointing in, so that it reads as the one place that is entered to recover.
    home = base.get("home")
    if home:
        hx, hy, hr = home["x"], home["y"], home["r"]
        ring(hx, hy, hr, 0.12, True)
        ring(hx, hy, hr - 0.55, 0.045, True, dash=0.9, gap=0.6)
        for k in range(24):
            a = 2 * np.pi * k / 24
            ca, sa = float(np.cos(a)), float(np.sin(a))
            line(hx + ca * (hr - 1.75), hy + sa * (hr - 1.75), hx + ca * (hr - 0.95), hy + sa * (hr - 0.95), 0.05, is_team=True)
# Camps and objectives: a broken neutral ring.
# A camp's place is road like the rest (the delivered pad, a pale blue disc, is not drawn: stage_scene.py); its
# two rings are painted here.
for c in m.get("camps", []):
    ring(c["x"], c["y"], 3.4, 0.045, dash=0.8, gap=0.8)
    ring(c["x"], c["y"], 2.75, 0.05)
    ring(c["x"], c["y"], 1.0, 0.035)
for o in m.get("objectives", []):
    ring(o["x"], o["y"], 6.0, 0.05, dash=1.2, gap=0.8)
    ring(o["x"], o["y"], 2.2, 0.07)

# ---- wear and water ---------------------------------------------------------------------------------------------

def noise(cells, octaves=4):
    """Smooth noise 0..1 over the texture; `cells` is the size of the largest features in metres."""
    total, weight = np.zeros((PY, PX), np.float32), 0.0
    for o in range(octaves):
        size = cells / (2 ** o)
        grid = rng.random((max(2, int(H / size) + 2), max(2, int(W / size) + 2))).astype(np.float32)
        layer = np.asarray(Image.fromarray(grid).resize((PX, PY), Image.BICUBIC), np.float32)
        total += layer / (2 ** o)
        weight += 1 / (2 ** o)
    return np.clip(total / weight, 0, 1)


centre = np.full((PY, PX), 99.0, np.float32)
for lane in m["lanes"]:
    points = lane["waypoints"]
    for a, b in zip(points, points[1:]):
        sl = window(a["x"], a["y"], b["x"], b["y"], 8)
        d, _ = segment_distance(sl, a["x"], a["y"], b["x"], b["y"])
        centre[sl] = np.minimum(centre[sl], d)
big, fine = noise(9.0), noise(1.6, 3)
wear = np.exp(-(centre / 2.6) ** 2) * (0.45 + 0.55 * big)            # the trodden middle of the lanes
wear = np.maximum(wear, np.clip((fine - 0.62) * 4, 0, 1) * 0.8)        # stains
wear = np.clip(wear, 0, 1)

# Water. The channel holds a height, not a mask: 0.5 is the shoreline, above it the ground lies under water, and
# the value climbs by about 0.5 over 25 cm of road, so the material can draw a shore that is soft and breaks up
# with the asphalt's grain instead of a cut-out edge. Where the water collects on a road in heavy rain:
big2, mid, along, lows = noise(26.0, 2), noise(2.7, 3), noise(6.0, 3), noise(1.7, 2)
# - in the gutters: a run of water along every kerb, 0.2 to 1.3 m inside it, that breaks off and starts again;
profile = np.clip(1.0 - np.abs(inside - 0.72) / 0.62, 0, 1)
v_gutter = (profile * 0.50 + (big * 0.5 + along * 0.5) * 0.9 - 0.96) * 5.0
# - in the ruts: two shallow tracks either side of a lane's middle, worn by what drove here, in runs of some metres;
rut = np.exp(-((centre - 1.55 - (big - 0.5) * 1.2) / (0.34 + 0.5 * fine)) ** 2)   # they wander and widen
v_rut = (rut * 0.30 + along * 0.5 + mid * 0.5 - 0.82) * 6.0
# - in low spots: pools of one to four metres, many in one stretch and few in the next (the large noise), more of
#   them where the road is worn, with small ones around them.
v_low = (mid + (big2 - 0.5) * 0.08 + wear * 0.05 - 0.685) * 8.0
v_small = (lows * 0.7 + mid * 0.3 + (big2 - 0.5) * 0.08 - 0.71) * 6.0
v = np.maximum(np.maximum(v_gutter, v_rut), np.maximum(v_low, v_small))
v = np.minimum(v, (inside - 0.32) * 4.0)                  # none on the kerb stone
water = 0.5 + 0.5 * np.clip(v, -1, 1)

rgba = np.stack([np.clip(paint + 0.5, 0, 1), team, wear, np.clip(water, 0, 1)], axis=-1)
Image.fromarray(np.round(rgba * 255).astype(np.uint8), "RGBA").save(f"{out}/T_GroundPaint_{m['id']}.png")
# The delivered manhole lid, as PNG for the importer (Unreal reads no WebP).
import os
lid_path = os.path.join(os.path.dirname(os.path.abspath(table_path)), "..", "world", "gen", "manhole.webp")
Image.open(lid_path).convert("RGB").save(f"{out}/T_Manhole.png")
json.dump({"width": W, "height": H, "bases": [[b["x"], b["y"], b["r"]] for b in m["bases"]]}, open(f"{out}/ground_{m['id']}.json", "w"))
print("baked %dx%d: walkable %.1f %%, paint %.2f %%, water on %.1f %% of the walkable ground" % (PX, PY, 100 * (inside > 0).mean(), 100 * (paint > 0).mean(), 100 * ((water > 0.5) & (inside > 0)).sum() / max(1, (inside > 0).sum())))
