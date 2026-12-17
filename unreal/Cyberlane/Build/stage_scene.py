#!/usr/bin/env python3
"""Writes the scene file of one still from a dumped map, the catalogues and a staging file.

    stage_scene.py <dumped scene.json> <figures_catalogue.json> <staging.json> <out scene.json>

The dump (Build/dump_scene.ts) holds the whole map as the layout code places it. The staging file says what one
picture shows: the camera, how far around it the world is built, which figures stand where in which clip, kit
added along the kerbs, lights, and the look. The playable area and what blocks it are never touched: added kit
stands on the deck (the script refuses a prop on walkable ground unless the staging file marks it "onRoad"), clear
of what the layout placed (it refuses a prop whose box meets a building, a shop front, a sign or other kit, and a
lamp within 2.5 m of a layout lamp's post).

Staging file:
  "camera": {"focusX", "focusY", "distance", "aspect", optional "pitch" and "fov" for a view that is not the match camera}
  "radius": metres around the focus within which meshes, lights and structures are kept
  "figures": [{"id": "sudo", "x": 118, "y": 125, "facing": degrees (0 = towards map +y, the camera; 90 = map +x),
               "team": "A" | "B", "clip": "idle", "at": seconds}]   team gives the rim and the ring their colour
  "props": [{"asset": "streetkit_street_bollard_lamp_ultra", "x", "y", "facing"}]   scaled as the layout scales that part
  "lights": [...]   added to the dump's lamps (Layers/SceneLightsLayer.cpp; "figuresOnly" lights reach figures alone)
  "frontLights": {"candela", "range", ...}   one coloured spot per shop front, in the colour of its sign (FRONTS)
  "lampLights": {"<asset>": {...}}           what each lamp model of "props" emits
  "env", "console", "lightScale", "materialScalars", "rain", ...: laid over the dump's look
  "dress": options of dress_scene.py (wear and clutter by rule), or false for the map as dumped
  "decals": [...]   added to the rule's decals (Layers/SceneDecalsLayer.cpp)
  "figureToon": {"scalars", "colors"}   parameters of the figures' drawn look (make_figure_toon.py)
  "include": a file beside the staging file with any of the above, shared by several stills
"""
import json
import math
import os
import sys

dump_path, catalogue_path, staging_path, out_path = sys.argv[1:5]
here = os.path.dirname(os.path.abspath(__file__))
scene = json.load(open(dump_path))
catalogue = json.load(open(catalogue_path))
bounds = json.load(open(os.path.join(here, "world_catalogue.json")))
staging = json.load(open(staging_path))
if "include" in staging:  # a look shared by several stills, in the staging file's directory; the staging file wins
    shared = json.load(open(os.path.join(os.path.dirname(staging_path), staging["include"])))
    merged = {**shared, **staging}
    for key in ("env", "materialScalars", "assetMaterials", "lampLights", "figureToon"):
        merged[key] = {**shared.get(key, {}), **staging.get(key, {})}
    for key in ("lights", "props", "console"):
        merged[key] = shared.get(key, []) + staging.get(key, [])
    staging = merged

camera = staging["camera"]
fx, fy, radius = camera["focusX"], camera["focusY"], staging.get("radius", 90)
TEAM = {"A": [1.0, 0.078, 0.323], "B": [0.686, 0.913, 0.042]}   # ff4f9a and d8f53a, linear

# The walkable grid of the dump (rules core), to keep added kit off the playable area.
grid = scene["map"]
cells = bytearray()
value = 0
for run in grid["walk"]:
    cells += bytes([value]) * run
    value ^= 1


def walkable(x, y):
    c, r = int(x / grid["cell"]), int(y / grid["cell"])
    return 0 <= c < grid["cols"] and 0 <= r < grid["rows"] and cells[r * grid["cols"] + c] == 1


def near(x, y):
    return math.hypot(x - fx, y - fy) <= radius


scene["camera"] = camera
# Ground and deck are one mesh each over the whole map and stay; everything else is kept around the focus.
# The camp pad is left out: the layout draws it with the floor's own material (worldView.ts gives it the trench's
# stock), here it came with its palette's pale blue, which under the lamps and the wear read as a day sky in a
# mirror. The camp's place is the wet road with its rings painted into the ground's map (bake_ground_map.py).
meshes = [m for m in scene["meshes"] if m["asset"] != "kit_camp_pad" and (m["asset"].startswith("ground_") or near(m["matrix"][12], m["matrix"][14]))]
# The dump already applied its own lightScale to the lamps; a staging file's lightScale is relative to that.
relative = staging.get("lightScale", 1.0)
lights = [dict(l, candela=l["candela"] * relative) for l in scene["lights"] if near(l["pos"][0], l["pos"][2])]

# ---- kit added along the kerbs -----------------------------------------------------------------------------------
# An added prop stands clear of what the layout placed. Its box (world_catalogue.json bounds through its matrix, the
# same boxes the engine draws) may not meet the box of a building, a shop front, a sign, a lamp, a bench or planter,
# the bases' kit or the camps' kit by more than CLEAR_TOUCH; a lamp keeps LAMP_SPACING from every lamp post of the
# layout. The hand-placed neon masts of live.json stood inside the shop terminal, the CREDENCE bank and a planter,
# in front of a shop sign and beside the layout's own masts, and burned all of it white.
# Kerb walls, rails and the deck's own slabs are left out: kit stands on and along them by design, and their
# boxes are too coarse to tell standing beside a kerb from standing in it.
CLEAR_FAMILIES = {"building", "lower", "street", "base", "furniture", "camp", "mount", "lantern", "guide"}
CLEAR_TOUCH = 0.02          # metres two boxes may overlap (models resting against each other)
LAMP_POSTS = ("street_lamp_neon", "street_bollard_lamp", "quay-lantern")   # dump_scene.ts LAMPS that stand on a post
LAMP_SPACING = 2.5          # metres between a staged lamp and a layout lamp post


def box_of(asset, matrix):
    """The map footprint (four corners, x and y) and the height range of a placed model's bounds."""
    b = bounds[asset]
    corners = []
    for bx, bz in ((b["min"][0], b["min"][1]), (b["max"][0], b["min"][1]), (b["max"][0], b["max"][1]), (b["min"][0], b["max"][1])):
        corners.append((matrix[0] * bx + matrix[8] * bz + matrix[12], matrix[2] * bx + matrix[10] * bz + matrix[14]))
    heights = [matrix[1] * bx + matrix[5] * by + matrix[9] * bz + matrix[13]
               for bx in (b["min"][0], b["max"][0]) for by in (b["min"][2], b["max"][2]) for bz in (b["min"][1], b["max"][1])]
    cx, cy = sum(x for x, _ in corners) / 4, sum(y for _, y in corners) / 4
    reach = max(math.hypot(x - cx, y - cy) for x, y in corners)
    return {"corners": corners, "low": min(heights), "high": max(heights), "centre": (cx, cy), "reach": reach}


def depth(a, b):
    """How deep two boxes overlap (separating axes of both footprints, and the height); 0 when they are apart."""
    overlap = min(a["high"], b["high"]) - max(a["low"], b["low"])
    for poly in (a["corners"], b["corners"]):
        for i in range(4):
            (x0, y0), (x1, y1) = poly[i], poly[(i + 1) % 4]
            nx, ny = y0 - y1, x1 - x0
            n = math.hypot(nx, ny)
            if n < 1e-9:
                continue
            pa = [(x * nx + y * ny) / n for x, y in a["corners"]]
            pb = [(x * nx + y * ny) / n for x, y in b["corners"]]
            overlap = min(overlap, min(max(pa), max(pb)) - max(min(pa), min(pb)))
    return max(overlap, 0.0)


obstacles = []
for m in scene["meshes"]:
    if m.get("family") in CLEAR_FAMILIES and m["asset"] in bounds and m["asset"] != "kit_camp_pad":
        obstacles.append((m, box_of(m["asset"], m["matrix"])))
layout_posts = [(m["matrix"][12], m["matrix"][14], m.get("name")) for m in scene["meshes"] if m.get("name") in LAMP_POSTS]


def clearance(asset, matrix):
    """What a prop placed with this matrix stands in, as readable lines (none when it stands clear)."""
    if asset not in bounds:
        return []
    mine, found = box_of(asset, matrix), []
    for m, other in obstacles:
        (ax, ay), (bx, by) = mine["centre"], other["centre"]
        if math.hypot(ax - bx, ay - by) > mine["reach"] + other["reach"]:
            continue
        d = depth(mine, other)
        if d > CLEAR_TOUCH:
            found.append("meets %s/%s (%s) at %.1f/%.1f by %.2f m" % (m.get("family"), m.get("name"), m["asset"], bx, by, d))
    if "lamp" in asset or "lantern" in asset:
        for x, y, name in layout_posts:
            gap = math.hypot(matrix[12] - x, matrix[14] - y)
            if gap < LAMP_SPACING:
                found.append("stands %.1f m from the layout's %s at %.1f/%.1f (at least %.1f m)" % (gap, name, x, y, LAMP_SPACING))
    return found


reference = {}
for m in scene["meshes"]:
    reference.setdefault(m["asset"], m["matrix"])
lamp_lights = staging.get("lampLights", {})
added = 0
refused = []
for index, p in enumerate(staging.get("props", [])):
    asset = p["asset"]
    if asset not in reference or not near(p["x"], p["y"]):
        continue
    if walkable(p["x"], p["y"]) and not p.get("onRoad"):
        raise SystemExit("prop %s at %.1f/%.1f stands on walkable ground" % (asset, p["x"], p["y"]))
    ref = reference[asset]
    sx, sy, sz = (math.hypot(*ref[i:i + 3]) * p.get("scale", 1.0) for i in (0, 4, 8))
    yaw = math.radians(p.get("facing", 0.0))
    c, s = math.cos(yaw), math.sin(yaw)
    lift = p.get("lift", ref[13])
    matrix = [c * sx, 0, -s * sx, 0, 0, sy, 0, 0, s * sz, 0, c * sz, 0, p["x"], lift, p["y"], 1]
    refused += ["props[%d] %s at %.2f/%.2f %s" % (index, asset, p["x"], p["y"], why) for why in clearance(asset, matrix)]
    meshes.append({"asset": asset, "matrix": matrix})
    added += 1
    lamp = lamp_lights.get(asset)
    if lamp:
        b = bounds[asset]
        height = lift + (b["max"][2] - b["min"][2]) * sy * lamp.get("at", 0.9)
        reach = lamp.get("reach", 0.0)   # the head hangs this far in front of the mast
        light = {k: v for k, v in lamp.items() if k not in ("at", "reach", "colors", "throw")}
        if "throw" in lamp:   # a head that throws its light forward and down, onto the road
            light["dir"] = [s * lamp["throw"], -1.0, c * lamp["throw"]]
        light["pos"] = [p["x"] + s * reach, height, p["y"] + c * reach]
        if "colors" in lamp:
            light["color"] = lamp["colors"][added % len(lamp["colors"])]
        if "color" in p:
            light["color"] = p["color"]
        lights.append(light)
if refused:
    raise SystemExit("%s: %d props stand in what the layout placed:\n  %s" % (staging_path, len(refused), "\n  ".join(refused)))

# ---- one coloured light per shop front ---------------------------------------------------------------------------
FRONTS = {
    "bao": [1.0, 0.42, 0.12], "sirene": [0.2, 0.8, 1.0], "gloss": [0.2, 1.0, 0.75], "opaline": [0.7, 0.4, 1.0],
    "longwave": [1.0, 0.72, 0.4], "kestrel": [0.35, 0.55, 1.0], "overvolt": [1.0, 0.85, 0.2], "everrest": [1.0, 0.2, 0.16],
    "higgsfield": [0.7, 1.0, 0.2],
}
front = staging.get("frontLights")
if front:
    for m in meshes:
        name = next((k for k in FRONTS if "hero_" + k in m["asset"]), None)
        if not name:
            continue
        mm = m["matrix"]
        flat = math.hypot(mm[8], mm[10]) or 1.0
        dx, dz = mm[8] / flat, mm[10] / flat                 # the front's outward direction on the map
        below = mm[13] < -1.0                                # a front of the promenade under the lane
        out = front.get("out", 2.2)
        light = {"kind": "spot", "pos": [mm[12] + dx * out, mm[13] + front.get("height", 4.6), mm[14] + dz * out],
                 "dir": [dx * 0.5, -0.87, dz * 0.5], "cone": front.get("cone", 62), "innerCone": 18,
                 "color": FRONTS[name], "candela": front.get("candela", 900) * (0.22 if below else 1.0),
                 "range": front.get("range", 15), "shadows": not below and front.get("shadows", True),
                 "volumetric": front.get("volumetric", 1.0), "sourceRadius": 0.3}
        lights.append(light)

scene["meshes"] = meshes
# ---- wear and clutter by rule (dress_scene.py); "dress": false leaves the map as dumped ----------------------------
if staging.get("dress", {}) is not False:
    from dress_scene import dress
    cells_path = os.path.join(here, "..", "..", "..", "art", "world", "gen", "decals", "decals.json")
    cells = json.load(open(cells_path)) if os.path.exists(cells_path) else {}
    options = dict(staging.get("dress", {}))
    map_path = os.path.join(here, "..", "..", "..", "content", "maps", "%s.json" % options.get("map", "district"))
    if os.path.exists(map_path):
        map_data = json.load(open(map_path))
        options["bases"] = map_data["bases"]
        # Where each base's Core stands (the plaza's front): the base's dressing is laid around it.
        options["cores"] = {s["team"]: [s["x"], s["y"]] for s in map_data["structures"] if s["kind"] == "core"}
    scene["lights"] = lights
    print("dressed:", dress(scene, cells, bounds, (fx, fy), radius, options))
    lights = scene["lights"]
    meshes = scene["meshes"]
scene["lights"] = lights + staging.get("lights", [])
scene.pop("lightScale", None)
for key in ("env", "materialScalars", "assetMaterials", "figureToon"):
    scene[key] = {**scene.get(key, {}), **staging.get(key, {})}
scene["console"] = scene.get("console", []) + staging.get("console", [])
for key in ("noShadowAssets", "rain", "rainDrops", "rainStrength", "rimStrength", "streetLifeLook"):
    if key in staging:
        scene[key] = staging[key]
scene["decals"] = scene.get("decals", []) + staging.get("decals", [])


# ---- figures -----------------------------------------------------------------------------------------------------
def entry(figure, matrix, clip="idle", at=0.0, paused=False, team=None, ring=None, structure=False):
    item = catalogue[figure]
    out = {"id": figure, "mesh": item["mesh"], "parts": item.get("parts", []), "matrix": matrix, "at": at, "paused": paused}
    if clip in item["clips"]:
        out["clip"] = item["clips"][clip]
    # The figure's mark for the drawn look (make_figure_toon.py), carried by the material parameter RimStrength:
    # 0.10 team A, 0.20 team B, 0.30 no team, 0.05 more for a structure.
    out["rim"] = TEAM.get(team, [1.0, 1.0, 1.0])
    out["rimStrength"] = {"A": 0.10, "B": 0.20}.get(team, 0.30) + (0.05 if structure else 0.0)
    if team and not structure:
        if ring:
            out["ring"] = TEAM[team]
            out["ringRadius"] = ring
    return out


figures = []
# "rigged": false leaves the structures out: in a live scene they come from the match's frame, not from the dump.
for r in scene.pop("rigged", []):
    if staging.get("rigged", True) and near(r["matrix"][12], r["matrix"][14]) and r["name"] in catalogue:
        side = "A" if r["matrix"][12] < grid["cols"] * grid["cell"] / 2 else "B"   # a structure belongs to its half of the map
        figures.append(entry(r["name"], r["matrix"], at=1.3 * len(figures), team=side, structure=True))
        # A structure's lamps light the road around it in its team's colour (World.md 5.8, structure light).
        tall = {"node": 5.2, "gate": 4.2, "core": 5.0}.get(r["name"], 4.0) * r["matrix"][5]
        glow = [0.5 + 0.5 * c for c in TEAM[side]]
        scene["lights"].append({"kind": "point", "pos": [r["matrix"][12], tall + 0.6, r["matrix"][14]], "color": glow, "candela": 420, "range": 13, "shadows": True, "volumetric": 0.8, "sourceRadius": 0.4})
        scene["lights"].append({"kind": "point", "pos": [r["matrix"][12], 1.2, r["matrix"][14] + 2.2], "color": TEAM[side], "candela": 60, "range": 6, "shadows": False, "volumetric": 0.3, "sourceRadius": 0.3})
for i, f in enumerate(staging.get("figures", [])):
    yaw = math.radians(f.get("facing", 0.0))
    c, s = math.cos(yaw), math.sin(yaw)
    k = f.get("scale", 1.0)
    matrix = [c * k, 0, -s * k, 0, 0, k, 0, 0, s * k, 0, c * k, 0, f["x"], f.get("height", 0.0), f["y"], 1]
    figures.append(entry(f["id"], matrix, f.get("clip", "idle"), f.get("at", 0.37 * i), f.get("paused", False), f.get("team"), f.get("ring", 0.62)))
scene["figures"] = figures
scene["source"]["staging"] = staging_path.split("/")[-1]
json.dump(scene, open(out_path, "w"))
print("%s: %d meshes (%d added), %d lights, %d figures" % (out_path, len(meshes), added, len(scene["lights"]), len(figures)))
