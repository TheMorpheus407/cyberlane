#!/usr/bin/env python3
"""The index of a map shot: per tile its file, cell, map rectangle and camera, and every object of the scene in it.

    index.py <tiles.json> <objects.json> <frame.json> <scene.json> <staging.json> <assets.json> <out dir>

  tiles.json    the plan (plan.py)
  objects.json  what the game drew (Trials/MapShot.cpp): every instance, mesh, figure, decal, light and effect
  frame.json    the held frame: the bodies, structures and camps the player's team knows of
  scene.json    the staged scene the game built the world from (Build/stage_scene.py out of Build/dump_scene.ts)
  staging.json  its staging file (Build/scenes/live.json), for the props it adds
  assets.json   asset key -> delivered model below art/ (the dump's model links)

Writes <out>/index.json (the tiles, each with its objects as [id, left, top, right, bottom, depth]: the pixel
rectangle the object's box covers in that picture and its distance from the camera in metres, nearest first; boxes
are not occluded, so an object hidden behind a house is listed too) and <out>/objects.json (the objects by id: kind,
asset, the model file, which build script placed it and how, the actor, position and box in map metres).
Standard library only (it runs on the build machine's plain python3).
"""
import json
import math
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from views import Match, Top  # noqa: E402


def main():
    tiles_path, objects_path, frame_path, scene_path, staging_path, assets_path, out = sys.argv[1:8]
    plan = json.load(open(tiles_path))
    drawn = json.load(open(objects_path))
    frame = json.load(open(frame_path))
    scene = json.load(open(scene_path))
    staging = json.load(open(staging_path))
    assets = json.load(open(assets_path)) if os.path.exists(assets_path) else {}
    staging_name = os.path.basename(staging_path)

    # ---- where each placed model came from: the layout (dump_scene.ts), the staging file's props, or the dressing
    placed = {}
    for i, m in enumerate(scene.get("meshes", [])):
        mm = m["matrix"]
        placed.setdefault((m["asset"], round(mm[12], 1), round(mm[14], 1)), []).append((mm[13], m, i))
    props = {}
    for i, p in enumerate(staging.get("props", [])):
        props[(p["asset"], round(p["x"], 1), round(p["y"], 1))] = i
    lights = {}
    for i, l in enumerate(scene.get("lights", [])):
        if "pos" in l:
            lights.setdefault((round(l["pos"][0], 0), round(l["pos"][2], 0)), []).append((l, i))

    def source_of_mesh(key, x, y, h):
        # The instance's place is the scene entry's translation (CyberlaneCoords::FromThreeMatrix); keys are rounded to
        # decimetres, so the neighbouring keys are looked at too, and the entry at the same height wins.
        found = []
        for kx in {round(x, 1), round(x + 0.05, 1), round(x - 0.05, 1)}:
            for ky in {round(y, 1), round(y + 0.05, 1), round(y - 0.05, 1)}:
                found += placed.get((key, kx, ky), [])
        if not found:
            return "unknown", None
        found.sort(key=lambda f: abs(f[0] - h))
        _, m, i = found[0]
        if "name" in m:
            return "layout %s/%s" % (m.get("family", "?"), m["name"]), i
        if (key, round(x, 1), round(y, 1)) in props:
            return "props[%d]" % props[(key, round(x, 1), round(y, 1))], i
        if key.startswith("ground_"):
            return "ground", i
        return "dress", i

    figures = []
    for e in frame.get("entities", []):
        figures.append((e["x"], e["y"], "frame entity %s %s %s team %s" % (e["id"], e["kind"], e["subtype"], e["team"])))
    for s in frame.get("structures", []):
        figures.append((s["x"], s["y"], "frame structure %s %s team %s" % (s["id"], s["mapId"], s["team"])))

    def nearest_figure(x, y):
        best = None
        for fx, fy, what in figures:
            d = math.hypot(fx - x, fy - y)
            if d < 2.0 and (best is None or d < best[0]):
                best = (d, what)
        return best[1] if best else None

    def cm(values):
        return [round(v, 2) for v in values] if values else values

    objects = []
    used_keys = set()
    for o in drawn:
        asset = o.get("asset") or ""
        rec = {"id": len(objects), "kind": o["kind"], "asset": asset, "actor": o["actor"], "at": cm([o.get("x"), o.get("y"), o.get("h")]), "box": cm(o.get("box"))}
        if o["kind"] in ("instance", "mesh", "skeletal", "decal"):
            rec["yaw"] = o.get("yaw")
            if o.get("scale") and any(abs(s - 1) > 1e-3 for s in o["scale"]):
                rec["scale"] = o["scale"]
        if "instance" in o:
            rec["inst"] = o["instance"]
        else:
            rec["comp"] = o["component"]
        if o["kind"] in ("primitive", "field", "niagara", "light", "skeletal"):
            rec["class"] = "%s on %s" % (o["class"], o["actorClass"])
        for k in ("colour", "intensity", "reach", "shadows", "size", "count"):
            if k in o:
                rec[k] = o[k]
        if asset.startswith("/Game/World/"):
            key = asset.split("/")[3]
            rec["key"] = key
            used_keys.add(key)
            rec["src"], si = source_of_mesh(key, o["x"], o["y"], o["h"])
            if si is not None:
                rec["sceneMesh"] = si
        elif o["kind"] == "decal":
            rec["src"] = "decal " + asset.rsplit(".", 1)[-1].replace("MI_", "", 1)
        elif o["kind"] == "skeletal":
            rec["src"] = nearest_figure(o["x"], o["y"]) or "figure"
        elif o["kind"] == "light":
            near = [(abs(l["pos"][1] - o["h"]), l, i) for l, i in lights.get((round(o["x"], 0), round(o["y"], 0)), []) if math.hypot(l["pos"][0] - o["x"], l["pos"][2] - o["y"]) < 0.1]
            if near:
                near.sort(key=lambda t: t[0])
                rec["src"] = "lights[%d]" % near[0][2]
            else:
                rec["src"] = "layer light"
        elif o["kind"] == "field":
            rec["src"] = "street air"
        else:
            rec["src"] = "layer"
        objects.append(rec)
    # The held frame's bodies, structures and camps as objects of their own (a figure's model is listed above too).
    for e in frame.get("entities", []):
        r = max(0.4, e.get("radius", 0.5))
        objects.append({"id": len(objects), "kind": "entity", "asset": e["subtype"], "src": "frame entity %s %s team %s" % (e["id"], e["kind"], e["team"]),
                        "at": cm([e["x"], e["y"], 0.0]), "box": cm([e["x"] - r, e["y"] - r, 0.0, e["x"] + r, e["y"] + r, 2.0])})
    for s in frame.get("structures", []):
        r = max(1.0, s.get("radius", 1.5))
        objects.append({"id": len(objects), "kind": "structure", "asset": s["kind"], "src": "frame structure %s %s lane %s team %s %s" % (s["id"], s["mapId"], s["lane"], s["team"], s["status"]),
                        "at": cm([s["x"], s["y"], 0.0]), "box": cm([s["x"] - r, s["y"] - r, 0.0, s["x"] + r, s["y"] + r, 5.5])})
    for c in frame.get("camps", []):
        objects.append({"id": len(objects), "kind": "camp", "asset": c["type"], "src": "frame camp %s %s buff %s" % (c["id"], c["state"], c["buff"] or "none"),
                        "at": cm([c["x"], c["y"], 0.0]), "box": cm([c["x"] - 3, c["y"] - 3, 0.0, c["x"] + 3, c["y"] + 3, 1.0])})
    sources = {
        "layout <family>/<name>": "placed by the layout code: Build/dump_scene.ts writes inventory() (packages/client/src/game/world/groundAudit/inventory.ts, "
                                  "the rules below packages/client/src/game/world/); the model file is assets[key]; fitInstall() in dump_scene.ts may move it",
        "props[<i>]": "the staging file's kit along the kerbs: Build/scenes/%s, props[i] (placed by Build/stage_scene.py)" % staging_name,
        "dress": "added by Build/dress_scene.py (south row buildings, scrap heap companions, clutter) when Build/stage_scene.py stages the scene",
        "ground": "a ground mesh Build/dump_scene.ts cuts from the map's walkable grid (groundGlb); materials by Build/make_ground.py",
        "decal <cell>": "a decal of Build/dress_scene.py: one cell of art/world/gen/decals/decals.json, its material MI_<cell> by Build/make_decals.py",
        "lights[<i>]": "the staged scene's lights[i]: lamps of Build/dump_scene.ts (LAMPS), Build/stage_scene.py (lampLights, frontLights, structure "
                       "lights) or the staging file's lights; drawn by Layers/SceneLightsLayer.cpp",
        "layer light": "a light a world layer or a figure makes itself (SteamLayer's drain lights, the figures' lights)",
        "street air": "rain, splashes, steam, traffic, sign auras: quads the material moves around the camera (Layers/*.cpp of CyberlaneWorld, "
                      "Build/make_street_life.py, Build/make_materials.py); in every picture",
        "frame ...": "what the held frame lists (bodies, structures, camps the player's team knows of); their models are the skeletal objects beside them",
        "figure": "a skeletal mesh of CyberlaneFigures not next to a frame body",
        "layer": "something else a world or figure layer draws (rings, grounds of procedural meshes); see class",
        "unknown": "a world mesh the staged scene does not list (should not happen)",
    }

    # A light is listed where its lamp is (its reach stays in the record); the grounds and the street air are in every
    # picture and are listed once, under "everywhere".
    for o in objects:
        if o["kind"] == "light" and o.get("box") and o.get("at"):
            x, y, h = o["at"]
            o["box"] = cm([x - 0.25, y - 0.25, h - 0.25, x + 0.25, y + 0.25, h + 0.25])
    def huge(o):
        b = o.get("box")
        return not b or b[3] - b[0] > 150 or b[4] - b[1] > 150
    everywhere = [o["id"] for o in objects if huge(o)]
    boxed = [o for o in objects if not huge(o)]
    W, H = plan["picture"]
    tiles_out = []
    for t in plan["tiles"]:
        if t["set"] == "top":
            view = Top(*t["rect"], W, H)
            x0, y0, x1, y1 = t["rect"]
            near = [o for o in boxed if o["box"][3] >= x0 and o["box"][0] <= x1 and o["box"][4] >= y0 and o["box"][1] <= y1]
        else:
            view = Match(t["camera"]["focus"][0], t["camera"]["focus"][1], t["camera"]["distance"], W, H)
            x0, y0, x1, y1 = t["rect"]
            # Tall things beyond the far edge show in the picture's upper part; low things south of the near edge do not.
            near = [o for o in boxed if o["box"][3] >= x0 - 30 and o["box"][0] <= x1 + 30 and o["box"][4] >= y0 - 60 and o["box"][1] <= y1 + 3]
        listed = []
        for o in near:
            rect, depth = view.box_pixels(o["box"])
            if rect:
                listed.append([o["id"]] + rect + [round(depth, 2)])
        listed.sort(key=lambda e: (e[5], e[0]))
        entry = {k: t[k] for k in ("file", "name", "set", "cell", "col", "row", "rect", "camera", "look") if k in t}
        for k in ("footprint", "inner", "stitch"):
            if k in t:
                entry[k] = t[k]
        entry["objects"] = listed
        tiles_out.append(entry)

    index = {"map": plan["map"], "mode": plan["mode"], "made": time.strftime("%Y-%m-%d %H:%M:%S %z"), "picture": plan["picture"],
             "frame": {k: frame.get(k) for k in ("map", "mode", "now", "tick", "selfEntity")},
             "objectsFile": "objects.json",
             "objectFields": "per tile: [object id, left, top, right, bottom, depth in metres]: the pixel rectangle the object's box covers in "
                             "that picture, nearest first; boxes are not occluded, so the first entries are what a pixel usually shows",
             "objectRecord": "objects.json, by id: kind, asset (the drawn asset's path), actor (and comp or inst: the component or the instance "
                             "of an instanced mesh), at [x, y, height] and box [x0, y0, h0, x1, y1, h1] in map metres (x east, y south), yaw "
                             "in degrees (a model's front towards map (sin yaw, cos yaw)), key (the asset key below /Game/World), src (see sources), "
                             "sceneMesh (the index into the staged scene's meshes)",
             "sources": sources, "assets": {k: assets[k] for k in sorted(used_keys) if k in assets},
             "everywhere": everywhere, "stitched": plan.get("stitched"), "tiles": tiles_out}
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "index.json"), "w") as f:
        # One tile per line: readable and greppable without loading the whole file.
        head = {k: v for k, v in index.items() if k != "tiles"}
        f.write(json.dumps(head, indent=1)[:-2] + ',\n "tiles": [\n')
        f.write(",\n".join("  " + json.dumps(t, separators=(",", ":")) for t in tiles_out))
        f.write("\n ]\n}\n")
    with open(os.path.join(out, "objects.json"), "w") as f:
        f.write("[\n" + ",\n".join(json.dumps(o, separators=(",", ":")) for o in objects) + "\n]\n")
    counts = {}
    for o in objects:
        counts[o["kind"]] = counts.get(o["kind"], 0) + 1
    unmatched = sum(1 for o in objects if o.get("src") == "unknown")
    print("index: %d tiles, %d objects (%s), %d in every picture, %d world meshes not found in the staged scene, %d listings"
          % (len(tiles_out), len(objects), ", ".join("%s %d" % kv for kv in sorted(counts.items())), len(everywhere), unmatched,
             sum(len(t["objects"]) for t in tiles_out)))


if __name__ == "__main__":
    main()
