#!/usr/bin/env python3
"""Writes Content/Data/figures.json, what the Figures module reads at run time to draw bodies from a frame.

    write_figure_data.py [out file]        (from the worktree root; default unreal/Cyberlane/Content/Data/figures.json)

Merges the import's catalogue (Build/figures_catalogue.json: the asset paths of meshes, pieces and sequences that
import_figures.py proved) with the delivered model tables (art/models/*_table.json: clip markers, run speeds,
radii) and the browser client's rules for which model a unit or structure is drawn with (G = packages/client/src/
game): UNIT_MODEL and MODEL_SCALE and MODEL_LIFT (G/worldLibrary.ts, G/units.ts:129-134), STRUCTURE_MODEL
(G/world/groundAudit/inventory.ts:57), the fade-ins of Figures.md section 4.1, and each model's gait
(Build/figures_gait.json, measured from the delivered files by Build/measure_stride.py).

The file is data of the build: the game reads it from the pak (DefaultGame.ini stages Content/Data).
"""
import json
import os
import sys

here = os.path.dirname(os.path.abspath(__file__))
repo = os.path.normpath(os.path.join(here, "..", "..", ".."))
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(repo, "unreal", "Cyberlane", "Content", "Data", "figures.json")
catalogue = json.load(open(os.path.join(here, "figures_catalogue.json")))
operatives = json.load(open(os.path.join(repo, "art", "models", "operatives", "operatives_table.json")))
units = json.load(open(os.path.join(repo, "art", "models", "units_table.json")))
structures = json.load(open(os.path.join(repo, "art", "models", "structures_table.json")))
# How each model walks, measured from the delivered files (Build/measure_stride.py --all); read by Anim/Gait.cpp.
gaits = json.load(open(os.path.join(here, "figures_gait.json")))

# Figures.md 4.1: fade-in per clip slot; a clip not named fades in over 0.1 s.
FADE_IN = {"idle": 0.2, "run": 0.15, "move": 0.15, "attack": 0.05, "cast": 0.05, "cast_self": 0.06, "channel": 0.18,
           "dash": 0.04, "stun": 0.08, "death": 0.1, "respawn": 0.0, "uplink": 0.16, "uplink_depart": 0.08,
           "uplink_arrive": 0.04, "victory": 0.25, "destroyed": 0.1, "damaged": 0.1}
UNIT_MODEL = {"melee": "drone_melee", "ranged": "drone_ranged", "siege": "drone_siege", "strays": "drone_melee",
              "discs": "scrub_disc", "hounds": "scrap_hound", "vendor": "vending_mimic", "wrecker": "wrecker_mech",
              "relay": "relay", "mech": "wrecker_mech", "sensor": "scrub_disc"}
MODEL_SCALE = {"melee": 1.15, "ranged": 1.32, "siege": 1.0, "strays": 1.18, "discs": 1.28, "hounds": 1.35,
               "vendor": 0.95, "wrecker": 1.3, "mech": 1.02, "sensor": 0.85}
MODEL_LIFT = {"relay": 0.16, "sensor": 0.95}
STRUCTURE_MODEL = {"outer": "node", "middle": "node", "gate": "gate", "core": "core"}


def markers(entry):
    return {k: float(v) for k, v in entry.items() if isinstance(v, (int, float)) and k in ("fire", "hit", "cast", "go", "land", "peak", "down", "snap")}


def fade(clip):
    for key in (clip, clip.split("_")[0]):
        if key in FADE_IN:
            return FADE_IN[key]
    return 0.1


def model(mid, clip_info):
    item = catalogue[mid]
    clips = {}
    for clip, asset in item["clips"].items():
        info = clip_info.get(clip, {})
        clips[clip] = {"asset": asset, "loop": bool(info.get("loop", clip in ("idle", "run", "move", "channel", "stun", "uplink"))),
                       "markers": markers(info.get("markers", info)), "fadeIn": fade(clip)}
    entry = {"mesh": item["mesh"], "parts": item.get("parts", []), "clips": clips}
    if gaits.get(mid, {}).get("legs"):
        entry["gait"] = {k: v for k, v in gaits[mid].items() if k in ("clip", "length", "planted", "reach", "legs")}
    return entry


data = {"_doc": "Written by unreal/Cyberlane/Build/write_figure_data.py; do not edit.", "operatives": {}, "units": {}, "structures": {},
        "unitModel": UNIT_MODEL, "unitScale": MODEL_SCALE, "unitLift": MODEL_LIFT, "structureModel": STRUCTURE_MODEL}
shared = operatives["clips"]
for fid, f in operatives["figures"].items():
    if fid not in catalogue:
        continue
    entry = model(fid, shared)
    entry["runSpeed"] = float(f.get("runSpeed", 4.3))
    entry["height"] = float(f.get("height", 1.9))
    data["operatives"][fid] = entry
for uid, u in units.items():
    if uid.startswith("_") or uid not in catalogue or u.get("kind") == "building" and uid != "relay":
        continue
    entry = model(uid, u.get("clips", {}))
    entry["radius"] = float(u.get("radius", 0.6))
    entry["speed"] = float(u.get("speed", 0) or 0)
    data["units"][uid] = entry
for sid, s in structures.items():
    if sid.startswith("_") or sid not in catalogue:
        continue
    entry = model(sid, s.get("clips", {}))
    entry["radius"] = float(s.get("radius", 1.5))
    entry["height"] = float(s.get("height", 5))
    data["structures"][sid] = entry
os.makedirs(os.path.dirname(out), exist_ok=True)
json.dump(data, open(out, "w"), indent=1, sort_keys=True)
print("%s: %d operatives, %d units, %d structures" % (out, len(data["operatives"]), len(data["units"]), len(data["structures"])))
