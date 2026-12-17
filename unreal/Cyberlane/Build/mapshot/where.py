#!/usr/bin/env python3
"""What is there: from a pixel of a tile, of the stitched map, or a map point to the objects of the map shot's index.

    where.py <dir> <tile file or name> <column> <row>    objects whose box covers that pixel of the tile, nearest first
    where.py <dir> stitched <column> <row>               the same for a pixel of <map>-top.jpg (its tile and map point)
    where.py <dir> map <x> <y>                           the tiles that show that map point, and the objects there

<dir> holds index.json and objects.json (Build/mapshot/mapshot.sh writes them beside the pictures). Boxes are not
occluded: the first entries are the nearest to the camera, which is usually what the pixel shows.
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from views import Match, Top  # noqa: E402


def load(d):
    index = json.load(open(os.path.join(d, "index.json")))
    objects = json.load(open(os.path.join(d, index.get("objectsFile", "objects.json"))))
    return index, {o["id"]: o for o in objects}


def describe(o, index):
    at = o.get("at") or [None, None, None]
    where = "at %.2f/%.2f h %.2f" % tuple(v or 0.0 for v in at)
    parts = ["#%d %s" % (o["id"], o["kind"]), o.get("asset", ""), where, o.get("src", "")]
    model = index.get("assets", {}).get(o.get("key", ""))
    if model:
        parts.append(model)
    if o.get("actor"):
        parts.append("actor %s %s" % (o["actor"], "instance %d" % o["inst"] if "inst" in o else o.get("comp", "")))
    return "  " + "  |  ".join(p for p in parts if p)


def at_pixel(index, objects, tile, col, row, limit=25):
    hits = [e for e in tile["objects"] if e[1] <= col <= e[3] and e[2] <= row <= e[4]]
    print("%s (%s %s): %d objects cover pixel %d/%d" % (tile["file"], tile["set"], tile["cell"], len(hits), col, row))
    for e in hits[:limit]:
        print(describe(objects[e[0]], index) + "  |  depth %.1f m" % e[5])


def main():
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    d, what, a, b = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4])
    index, objects = load(d)
    W, H = index["picture"]
    tiles = index["tiles"]
    if what == "stitched":
        s = index["stitched"]
        x, y = s["origin"][0] + a / s["ppm"], s["origin"][1] + b / s["ppm"]
        print("stitched pixel %d/%d = map %.2f/%.2f" % (a, b, x, y))
        what, a, b = "map", x, y
    if what == "map":
        for t in tiles:
            view = Top(*t["rect"], W, H) if t["set"] == "top" else Match(t["camera"]["focus"][0], t["camera"]["focus"][1], t["camera"]["distance"], W, H)
            p = view.pixel(a, b, 0.0)
            if p and 0 <= p[0] < W and 0 <= p[1] < H:
                at_pixel(index, objects, t, int(p[0]), int(p[1]), 8)
        return
    tile = next((t for t in tiles if t["file"] == what or t["name"] == what or t["file"] == os.path.basename(what)), None)
    if not tile:
        sys.exit("no tile %s" % what)
    at_pixel(index, objects, tile, a, b)


if __name__ == "__main__":
    main()
