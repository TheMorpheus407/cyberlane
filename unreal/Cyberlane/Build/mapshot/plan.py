#!/usr/bin/env python3
"""Plans the tiles of a map shot: the game's plan (Trials/MapShot.cpp) and the table of tiles the index is made from.

    plan.py <content/maps/<id>.json> <out dir> [options]

Writes <out>/plan.txt (one command per line, read by the game) and <out>/tiles.json (per tile: name, set, cell,
file, camera, map rectangle, and for the top set where its inner part goes in the stitched map).

Two sets:
  top    straight down without perspective over --area, --ppm pixels per metre, tiles of --size with --margin pixels
         on every side that overlap the neighbours (the stitched map takes each tile's inner part; the margin keeps
         the light that blooms in from outside a tile and the temporal upscaler's edge out of it)
  cam    the match camera (pitch 52, vertical field 35, --distance) over a grid of focus points --step metres apart
         over --cam-area: the playable area and the city's edge, each picture overlapping its neighbours
"""
import argparse
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from views import Match, Top, cell_name  # noqa: E402


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("map_json")
    a.add_argument("out")
    a.add_argument("--sets", default="top,cam", help="which sets, comma separated (top, cam)")
    a.add_argument("--size", default="3840x2560", help="picture size of every tile")
    a.add_argument("--ppm", type=float, default=200.0, help="top: pixels per metre (the match camera at 3840 x 2560 sees 121 to 201 on the ground)")
    a.add_argument("--margin", type=int, default=128, help="top: pixels on each side shared with the neighbours")
    a.add_argument("--area", default=None, help="top: x0,y0,x1,y1 in metres (default: the map with 30 m of city around it)")
    a.add_argument("--cam-area", default=None, help="cam: x0,y0,x1,y1 range of the focus (default: 16 m beyond the map west and east, 8 m north, 18 m south)")
    a.add_argument("--step", type=float, default=16.0, help="cam: metres between focus points")
    a.add_argument("--distance", type=float, default=24.0, help="cam: camera distance (the game's default zoom)")
    a.add_argument("--mode", default="4v4")
    a.add_argument("--map", default=None, help="map id for the play line (default: the file's id)")
    a.add_argument("--hold", type=float, default=0.0)
    a.add_argument("--warmup", type=float, default=12.0)
    a.add_argument("--settle", type=float, default=2.0)
    a.add_argument("--only", default=None, help="comma separated cells to keep (a trial run)")
    a.add_argument("--top-rain", default="on", choices=("on", "off"), help="top: the rain's streaks")
    a.add_argument("--top-volumetric", default="on", choices=("on", "off"), help="top: the volumetric fog")
    a.add_argument("--fog", default="off", choices=("on", "off"),
                   help="the fog of war in the world (off: the whole map is seen; on: as the own team sees it at the held moment)")
    o = a.parse_args()

    m = json.load(open(o.map_json))
    map_id = o.map or m.get("id") or os.path.basename(o.map_json).split(".")[0]
    W, H = (int(v) for v in o.size.split("x"))
    sets = [s.strip() for s in o.sets.split(",") if s.strip()]
    only = set(o.only.split(",")) if o.only else None
    tiles = []

    if "top" in sets:
        x0, y0, x1, y1 = (float(v) for v in (o.area or "%g,%g,%g,%g" % (-30, -30, m["width"] + 30, m["height"] + 30)).split(","))
        inner_w, inner_h = (W - 2 * o.margin) / o.ppm, (H - 2 * o.margin) / o.ppm
        cols, rows = int(math.ceil((x1 - x0) / inner_w - 1e-9)), int(math.ceil((y1 - y0) / inner_h - 1e-9))
        # The grid is centred on the area; it covers it whole.
        gx0 = (x0 + x1) / 2 - cols * inner_w / 2
        gy0 = (y0 + y1) / 2 - rows * inner_h / 2
        pad = o.margin / o.ppm
        stitched = {"set": "top", "cols": cols, "rows": rows, "ppm": o.ppm, "origin": [round(gx0, 4), round(gy0, 4)],
                    "size": [cols * (W - 2 * o.margin), rows * (H - 2 * o.margin)],
                    "rect": [round(gx0, 4), round(gy0, 4), round(gx0 + cols * inner_w, 4), round(gy0 + rows * inner_h, 4)],
                    "margin": o.margin}
        for r in range(rows):
            for k in range(cols):
                c = k if r % 2 == 0 else cols - 1 - k   # serpentine: short moves keep streamed textures warm
                ix0, iy0 = gx0 + c * inner_w, gy0 + r * inner_h
                view = Top(ix0 - pad, iy0 - pad, ix0 + inner_w + pad, iy0 + inner_h + pad, W, H)
                cell = cell_name(c, r)
                tiles.append({"name": "%s-top-%s" % (map_id, cell), "set": "top", "cell": cell, "col": c, "row": r, "camera": view.describe(),
                              "rect": view.describe()["rect"], "inner": [round(v, 4) for v in (ix0, iy0, ix0 + inner_w, iy0 + inner_h)],
                              "stitch": {"left": c * (W - 2 * o.margin), "top": r * (H - 2 * o.margin), "crop": [o.margin, o.margin, W - 2 * o.margin, H - 2 * o.margin]}})
    else:
        stitched = None

    if "cam" in sets:
        fx0, fy0, fx1, fy1 = (float(v) for v in (o.cam_area or "%g,%g,%g,%g" % (-16, -8, m["width"] + 16, m["height"] + 18)).split(","))
        cols = int(math.floor((fx1 - fx0) / o.step + 1e-9)) + 1
        rows = int(math.floor((fy1 - fy0) / o.step + 1e-9)) + 1
        for r in range(rows):
            for k in range(cols):
                c = k if r % 2 == 0 else cols - 1 - k
                fx, fy = fx0 + c * o.step, fy0 + r * o.step
                view = Match(fx, fy, o.distance, W, H)
                foot = view.footprint()
                xs, ys = [p[0] for p in foot], [p[1] for p in foot]
                cell = cell_name(c, r)
                tiles.append({"name": "%s-cam-%s" % (map_id, cell), "set": "cam", "cell": cell, "col": c, "row": r, "camera": view.describe(),
                              "footprint": [[round(x, 3), round(y, 3)] for x, y in foot],
                              "rect": [round(min(xs), 3), round(min(ys), 3), round(max(xs), 3), round(max(ys), 3)]})

    if only:
        tiles = [t for t in tiles if t["cell"] in only or t["name"] in only]
    os.makedirs(o.out, exist_ok=True)
    with open(os.path.join(o.out, "plan.txt"), "w") as f:
        f.write("# Build/mapshot/plan.py %s\n" % " ".join(sys.argv[1:]))
        f.write("play %s %s\nhold %g\nwarmup %g\nsettle %g\n" % (o.mode, map_id, o.hold, o.warmup, o.settle))
        if o.fog == "off":
            # The fog of war in the world (CyberlaneWorld's FogOfWarLayer, console variable Cyberlane.FogOfWar) would
            # darken everything the own team does not see; the map shot is for finding faults in the whole map.
            f.write("look exec Cyberlane.FogOfWar 0\n")
        looks ={"top": {"rain": o.top_rain, "volumetric": o.top_volumetric}, "cam": {"rain": "on", "volumetric": "on"}}
        current = {}
        for t in tiles:
            for key, value in looks[t["set"]].items():
                if current.get(key) != value:
                    f.write("look %s %s\n" % (key, value))
                    current[key] = value
            if t["set"] == "top":
                f.write("top %s %.4f %.4f %.4f %.4f\n" % (t["name"], *t["rect"]))
            else:
                f.write("match %s %.4f %.4f %g\n" % (t["name"], t["camera"]["focus"][0], t["camera"]["focus"][1], o.distance))
    for t in tiles:
        t["file"] = t["name"] + ".jpg"
        t["look"] = looks[t["set"]]
    json.dump({"map": map_id, "mode": o.mode, "picture": [W, H], "hold": o.hold, "settle": o.settle, "stitched": stitched,
               "camDistance": o.distance, "camStep": o.step, "tiles": tiles}, open(os.path.join(o.out, "tiles.json"), "w"), indent=1)
    print("%s: %d tiles (%s)%s" % (map_id, len(tiles), ", ".join("%s %d" % (s, sum(1 for t in tiles if t["set"] == s)) for s in sets),
                                    "; stitched top %d x %d px" % tuple(stitched["size"]) if stitched else ""))


if __name__ == "__main__":
    main()
