#!/usr/bin/env python3
"""The clips as rows of frames: plans the pages the engine draws (Staging/ClipSheet.cpp) and puts its stills beside
the same poses rendered from the delivered file (clip_reference.py in Blender).

    clip_sheet.py plan <dumped scene.json> <work dir> [--only=opal,lux] [--frames=12]
    clip_sheet.py compose <work dir> <out dir> [--width=2400] [--quality=84]

`plan` writes, per view, a scene file and a sheet file into <work dir>:
  close   Operatives and small units, three clips per page, twelve times per clip, a long lens at 25 degrees on a
          bare floor under plain light: limbs, joints, the ground under the feet
  large   the Wrecker and the structures, one clip per page, ten times
  match   every clip at the match camera in the night of the game, as a player sees it (the dump must be District's:
          the rows stand in the middle of its lower lane)
and reference.json: what Blender renders of each delivered file (the same clip times, the same angle and scale).
`compose` cuts every clip's row out of the engine's stills and sets Blender's row under it: <out dir>/<model>-<n>.jpg.

Times: a looping clip is shown at k/n of its length (the next would be the first again), a one-shot from its first
to its last frame.
"""
import json
import math
import os
import sys

here = os.path.dirname(os.path.abspath(__file__))
repo = os.path.normpath(os.path.join(here, "..", "..", ".."))
ASPECT = 3440 / 1440
CENTRE_Y = 42.5
RESX, RESY = 3440, 1440
UNIT_OF = {"drone_melee": "melee", "drone_ranged": "ranged", "drone_siege": "siege", "scrub_disc": "discs", "scrap_hound": "hounds",
           "vending_mimic": "vendor", "wrecker_mech": "wrecker", "relay": "relay"}
STRUCTURE_OF = {"node": ("outer", 1.5), "gate": ("gate", 2.0), "core": ("core", 3.0)}
# View: pitch and vertical field of view in degrees, distance in metres, the grid on the floor, the body's box.
VIEWS = {
    "close": {"pitch": 25, "fov": 6.7, "distance": 57, "cols": 12, "rows": 3, "dx": 1.55, "dy": 5.6, "tall": 2.4, "focus": (120, 40.6)},
    "large": {"pitch": 40, "fov": 6.6, "distance": 86, "cols": 5, "rows": 2, "dx": 6.4, "dy": 12.0, "tall": 6.6, "below": 0.3, "focus": (120, 41.0)},
    "match": {"cols": 12, "rows": 3, "dx": 2.3, "dy": 3.0, "tall": 2.6, "focus": (120, 125)},   # the middle of District's lower lane
}


DATA = json.load(open(os.path.join(here, "..", "Content", "Data", "figures.json")))


def arg(name, default=None):
    for a in sys.argv:
        if a.startswith("--" + name + "="):
            return a.split("=", 1)[1]
    return default


def models(only):
    """[(model id, kind, name the table knows it by, scale or None, view group, {clip: (seconds, loop)})]."""
    catalogue = json.load(open(os.path.join(here, "figures_catalogue.json")))
    data = DATA
    out = []
    for mid in sorted(catalogue):
        if only and mid not in only:
            continue
        proof = catalogue[mid]["proof"]
        if mid in data["operatives"]:
            kind, name, scale, group, info = "operative", mid, None, "close", data["operatives"][mid]
        elif mid in STRUCTURE_OF:
            kind, (name, radius), group, info = "structure", STRUCTURE_OF[mid], "large", data["structures"][mid]
            scale = min(1.0, radius / (info["radius"] + 0.001))
        else:
            kind, name, scale, group, info = "unit", UNIT_OF[mid], None, "large" if mid in ("wrecker_mech", "relay") else "close", data["units"][mid]
        clips = {c: (proof[c]["seconds"], bool(info["clips"][c]["loop"])) for c in sorted(info["clips"])}
        out.append((mid, kind, name, scale, group, clips))
    return out


def dense_rows():
    """--rows=opal:attack_ranged_2:0.05:0.0167,...: only these clips, from a start in steps (every frame of a passage)."""
    wanted = {}
    for item in (arg("rows") or "").split(","):
        if item:
            mid, clip, start, step = item.split(":")
            wanted[(mid, clip)] = (float(start), float(step))
    return wanted


def times(seconds, loop, n):
    return [round(seconds * k / n, 4) for k in range(n)] if loop else [round(seconds * k / (n - 1), 4) for k in range(n)]


STATES = [  # (model, label, the body's own clip and time (None: its end), the state clips laid over it)
    ("node", "intact", ("idle", 0.0), []),
    ("node", "damaged", ("idle", 0.0), [("damaged", None)]),
    ("gate", "intact", ("idle", 0.0), []),
    ("gate", "damaged", ("idle", 0.0), [("damaged", None)]),
    ("gate", "down", ("shutdown", None), [("damaged", None)]),
    ("core", "protected", ("idle", 0.0), []),
    ("core", "protected, damaged", ("idle", 0.0), [("damaged", None)]),
    ("core", "vulnerable", ("idle", 0.0), [("open", None)]),
    ("core", "vulnerable, damaged", ("idle", 0.0), [("damaged", None), ("open", None)]),
    ("gate", "reboot at its middle", ("idle", 0.0), [("reboot", 0.5)]),
]


def states_page(everything, view):
    """The structures' states of Figures.md 7 as the live path lays them: one body per state, in STATES' order."""
    by_id = {m[0]: m for m in everything}
    cells = []
    for k, (mid, _label, (clip, at), layers) in enumerate(STATES):
        _, kind, name, scale, _, clips = by_id[mid]
        end = lambda c: clips[c][0] - 0.002
        cells.append({"kind": kind, "model": name, "scale": round(scale, 4), "facing": 0, "clip": clip, "time": end(clip) if at is None else at,
                      "x": round(120 + (k % view["cols"] - (view["cols"] - 1) / 2) * view["dx"], 3),
                      "y": round(CENTRE_Y + (k // view["cols"] - (view["rows"] - 1) / 2) * view["dy"], 3),
                      "layers": [{"clip": c, "time": end(c) if t is None else clips[c][0] * t, "weight": 1.0} for c, t in layers]})
    return {"name": "large-states", "cells": cells}


def plan():
    dump, work = sys.argv[2], sys.argv[3]
    only = [s for s in (arg("only") or "").split(",") if s]
    frames = int(arg("frames", "12"))
    os.makedirs(work, exist_ok=True)
    scene = json.load(open(dump))
    everything = models(only)
    dense = dense_rows()
    manifest = {"views": {}, "reference": []}
    for view_name, view in VIEWS.items():
        group = "large" if view_name == "large" else "close"
        cols, rows = view["cols"], view["rows"]
        n = min(frames, cols) if view_name != "large" else cols * rows
        fx, fy = view["focus"]
        centre_x, centre_y = (fx, fy) if view_name == "match" else (120, CENTRE_Y)
        pages, rows_out = [], []
        for mid, kind, name, scale, model_group, clips in everything:
            if view_name != "match" and model_group != group:
                continue
            if view_name == "match" and model_group == "large" and kind == "structure":
                continue
            per_page = 1 if view_name == "large" else rows
            names = [c for c in clips if not dense or (mid, c) in dense]
            for start in range(0, len(names), per_page):
                page = {"name": "%s-%s-%02d" % (view_name, mid, start // per_page), "cells": []}
                for r, clip in enumerate(names[start:start + per_page]):
                    seconds, loop = clips[clip]
                    ts = times(seconds, loop, n)
                    if (mid, clip) in dense:
                        ts = [round(min(seconds, dense[(mid, clip)][0] + k * dense[(mid, clip)][1]), 4) for k in range(n)]
                    for k, t in enumerate(ts):
                        row = r if view_name != "large" else k // cols
                        col = k % cols
                        x = centre_x + (col - (cols - 1) / 2) * view["dx"]
                        y = centre_y + (row - (rows - 1) / 2) * view["dy"]
                        cell = {"kind": kind, "model": name, "x": round(x, 3), "y": round(y, 3), "facing": 0, "clip": clip, "time": t}
                        if scale is not None:
                            cell["scale"] = round(scale, 4)
                        if view_name == "match":
                            cell["rim"] = scene.get("rimStrength", 1.6)
                        page["cells"].append(cell)
                    rows_out.append({"model": mid, "clip": clip, "seconds": seconds, "loop": loop, "page": page["name"], "row": r, "times": ts})
                pages.append(page)
            if view_name != "match":
                shown = scale or (DATA["unitScale"].get(name, 1.0) if kind == "unit" else 1.0)
                manifest["reference"].append({"model": mid, "view": view_name, "scale": shown, "lift": DATA["unitLift"].get(name, 0.0) if kind == "unit" else 0.0,
                                              "clips": {r["clip"]: r["times"] for r in rows_out if r["model"] == mid}})
        if view_name == "large" and not dense and {"node", "gate", "core"} <= {m[0] for m in everything}:
            pages.append(states_page(everything, view))
        sheet = {"out": "@OUT@", "settle": 6.0, "hold": 40, "pages": pages}
        json.dump(sheet, open(os.path.join(work, "sheet-%s.json" % view_name), "w"))
        staged = dict(scene)
        staged["figures"] = []
        if view_name == "match":
            staged["camera"] = {"focusX": fx, "focusY": fy, "distance": 24, "aspect": ASPECT}
        else:
            # A bare floor under plain light: the ground of the map, nothing on it, no rain, no haze.
            staged["camera"] = {"focusX": fx, "focusY": fy, "distance": view["distance"], "aspect": ASPECT, "pitch": view["pitch"], "fov": view["fov"]}
            staged["meshes"] = [m for m in scene["meshes"] if m["asset"].startswith("ground_")]
            staged.pop("rain", None)
            env = dict(scene.get("env", {}))
            env.update({"fogDensity": 0.0, "fogExtinction": 0.0, "bloom": 0.1, "vignette": 0.0, "skyIntensity": 1.6, "skyColor": [0.8, 0.85, 1.0], "moonLux": 0.0})
            staged["env"] = env
            staged["lights"] = [
                {"kind": "directional", "dir": [-0.35, -0.8, -0.5], "lux": 5.0, "color": [1.0, 0.97, 0.92], "shadows": True},
                {"kind": "directional", "dir": [0.6, -0.5, -0.6], "lux": 1.6, "color": [0.85, 0.9, 1.0]},
            ]
        json.dump(staged, open(os.path.join(work, "scene-%s.json" % view_name), "w"))
        manifest["views"][view_name] = {"view": view, "rows": rows_out, "pages": len(pages)}
        print("%s: %d pages, %d clip rows" % (view_name, len(pages), len(rows_out)))
    json.dump(manifest, open(os.path.join(work, "manifest.json"), "w"), indent=1)


def compose():
    from PIL import Image, ImageDraw, ImageFont
    try:
        font = ImageFont.load_default(size=22)
    except TypeError:
        font = ImageFont.load_default()
    work, out = sys.argv[2], sys.argv[3]
    width = int(arg("width", "2400"))
    quality = int(arg("quality", "84"))
    os.makedirs(out, exist_ok=True)
    manifest = json.load(open(os.path.join(work, "manifest.json")))
    for view_name in ("close", "large"):
        entry = manifest["views"][view_name]
        view = entry["view"]
        cols, rows = view["cols"], view["rows"]
        by_model = {}
        for row in entry["rows"]:
            by_model.setdefault(row["model"], []).append(row)
        for mid, clip_rows in by_model.items():
            strips = []
            for row in clip_rows:
                still = os.path.join(work, "stills", row["page"] + ".png")
                if not os.path.exists(still):
                    continue
                page = Image.open(still).convert("RGB")
                pixels = json.load(open(still[:-4] + ".json"))
                names = [r for r in clip_rows if r["page"] == row["page"]]
                first = names.index(row) * len(row["times"]) if view_name != "large" else 0
                bands = [row["row"]] if view_name != "large" else list(range(rows))
                for band in bands:
                    cell_px = pixels[first + (band * cols if view_name == "large" else 0):][:cols]
                    per_metre = cell_px[0][1] - cell_px[0][3]
                    step = (cell_px[-1][0] - cell_px[0][0]) / (len(cell_px) - 1)
                    left = cell_px[0][0] - step / 2
                    bottom = cell_px[0][1] + view.get("below", 0.12) * view["tall"] * per_metre
                    top = cell_px[0][1] - view["tall"] * per_metre
                    engine = page.crop((round(left), round(top), round(left + step * cols), round(bottom)))
                    cells = []
                    for k in range(cols):
                        index = k + (band * cols if view_name == "large" else 0)
                        ref = os.path.join(work, "reference", mid, "%s-%02d.png" % (row["clip"], index))
                        cells.append(Image.open(ref).convert("RGB") if os.path.exists(ref) else None)
                    cw, ch = engine.width // cols, engine.height
                    delivered = Image.new("RGB", engine.size, (60, 60, 66))
                    for k, cell in enumerate(cells):
                        if cell is not None:
                            delivered.paste(cell.resize((cw, ch)), (k * cw, 0))
                    strip = Image.new("RGB", (engine.width, engine.height * 2 + 34), (16, 16, 20))
                    draw = ImageDraw.Draw(strip)
                    stamp = "  ".join("%.2f" % t for t in row["times"][band * cols:(band + 1) * cols] if view_name == "large") if view_name == "large" else "  ".join("%.2f" % t for t in row["times"])
                    draw.text((8, 4), "%s  %s  %.3f s%s   top: engine (live path)   bottom: delivered file (Blender)   t = %s" % (
                        mid, row["clip"], row["seconds"], "  loop" if row["loop"] else "", stamp), fill=(235, 235, 235), font=font)
                    strip.paste(engine, (0, 34))
                    strip.paste(delivered, (0, 34 + engine.height))
                    strips.append(strip)
            per_file = 3 if view_name == "close" else 2
            for i in range(0, len(strips), per_file):
                group = strips[i:i + per_file]
                sheet = Image.new("RGB", (max(s.width for s in group), sum(s.height for s in group)), (16, 16, 20))
                at = 0
                for s in group:
                    sheet.paste(s, (0, at))
                    at += s.height
                if sheet.width > width:
                    sheet = sheet.resize((width, round(sheet.height * width / sheet.width)), Image.LANCZOS)
                sheet.save(os.path.join(out, "%s-%02d.jpg" % (mid, i // per_file)), quality=quality)
    still = os.path.join(work, "stills", "large-states.png")
    if os.path.exists(still):
        page = Image.open(still).convert("RGB")
        page = page.resize((width, round(page.height * width / page.width)), Image.LANCZOS)
        ImageDraw.Draw(page).text((8, 4), "structure states as the live path lays them, by rows: " + "; ".join("%s %s" % (m, l) for m, l, _, _ in STATES), fill=(255, 255, 255), font=font)
        page.save(os.path.join(out, "structure-states.jpg"), quality=quality)
    entry = manifest["views"]["match"]
    seen = set()
    for row in entry["rows"]:
        if row["page"] in seen:
            continue
        seen.add(row["page"])
        still = os.path.join(work, "stills", row["page"] + ".png")
        if os.path.exists(still):
            page = Image.open(still).convert("RGB")
            page = page.resize((width, round(page.height * width / page.width)), Image.LANCZOS)
            labels = [r["clip"] for r in entry["rows"] if r["page"] == row["page"]]
            ImageDraw.Draw(page).text((8, 4), "%s at the match camera, rows from the back: %s" % (row["model"], ", ".join(labels)), fill=(255, 255, 255), font=font)
            page.save(os.path.join(out, row["page"] + ".jpg"), quality=quality)


if __name__ == "__main__":
    {"plan": plan, "compose": compose}[sys.argv[1]]()
