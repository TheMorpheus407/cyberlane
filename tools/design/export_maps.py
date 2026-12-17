#!/usr/bin/env python3
"""Exports both map layouts from layout.py to content/maps/*.json, the map format of the rules core.

Units in the output are metres (0.1 m per diagram pixel), origin top left, x to the right, y down.
Walkable ground is a union of capsules and discs: a drawn stroke of width w becomes capsules of radius w / 2.
Team A owns the left half, team B the right half. Run after every change to layout.py:

    python3 tools/design/export_maps.py            # writes content/maps/
    python3 tools/design/export_maps.py --check    # exits 1 if the files on disk are stale
"""
import json, os, sys
from layout import DISTRICT, BACKSTREET, METRES_PER_PIXEL

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "content", "maps")


def m(v):
    """Pixels to metres, rounded so that the JSON carries no float noise."""
    return round(v * METRES_PER_PIXEL, 3)


def pt(p):
    return {"x": m(p[0]), "y": m(p[1])}


def capsules(path, width, tag):
    out = []
    for a, b in zip(path, path[1:]):
        if a == b:
            continue
        out.append({"shape": "capsule", "tag": tag, "ax": m(a[0]), "ay": m(a[1]), "bx": m(b[0]), "by": m(b[1]),
                    "r": m(width / 2)})
    return out


def disc(p, radius, tag):
    return {"shape": "disc", "tag": tag, "x": m(p[0]), "y": m(p[1]), "r": m(radius)}


def base(team, L, tx):
    """A base: the plaza (x, y, r), the home area inside it (healing, shop, sortie) and the spawn pads."""
    return {"team": team, **pt(tx(L.BASE)), "r": m(L.BASE_RADIUS),
            "home": {**pt(tx(L.HOME)), "r": m(L.HOME_RADIUS)}, "spawns": [pt(tx(p)) for p in L.SPAWNS]}


def unique(items):
    seen, out = set(), []
    for it in items:
        key = json.dumps(it, sort_keys=True)
        if key not in seen:
            seen.add(key); out.append(it)
    return out


def district():
    L = DISTRICT; W, H = L.W, L.H
    mx = lambda p: (W - p[0], p[1]); my = lambda p: (p[0], H - p[1])
    quad = lambda path: [path, [my(p) for p in path], [mx(p) for p in path], [mx(my(p)) for p in path]]
    walk = []
    top = L.TOP_LANE + [mx(p) for p in reversed(L.TOP_LANE)]
    lanes = {"top": top, "bottom": [my(p) for p in top]}
    for path in lanes.values(): walk += capsules(path, L.LANE_WIDTH, "lane")
    for p in (L.BASE, mx(L.BASE)): walk.append(disc(p, L.BASE_RADIUS, "base"))
    walk += capsules(L.TRENCH, L.TRENCH_WIDTH, "trench")
    for p in L.PITS: walk.append(disc(p, L.PIT_RADIUS, "pit"))
    for path in L.ALLEYS_TOP:
        for q in quad(path): walk += capsules(q, L.ALLEY_WIDTH, "alley")
    for path in L.ALLEYS_MID:
        for q in (path, [mx(p) for p in path]): walk += capsules(q, L.ALLEY_WIDTH, "alley")
    for path in L.LINKS:
        for q in quad(path): walk += capsules(q, L.LINK_WIDTH, "link")
    camps = []
    for half, entries in (("top", L.CAMPS_TOP), ("bottom", L.CAMPS_BOTTOM)):
        for (p, kind, buff, _) in entries:
            for side, q in (("A", p), ("B", mx(p))):
                walk.append(disc(q, L.POCKET_RADIUS, "pocket"))
                n = sum(1 for c in camps if c["side"] == side and c["type"] == kind) + 1
                camps.append({"id": f"{side}.{kind}.{n}", "type": kind, "side": side, "half": half,
                              "buff": buff or None, **pt(q)})
    structures = []
    for team, tx in (("A", lambda p: p), ("B", mx)):
        structures.append({"id": f"{team}.core", "team": team, "lane": None, "kind": "core", **pt(tx(L.CORE))})
        for lane, ty in (("top", lambda p: p), ("bottom", my)):
            for (p, label) in L.NODES_TOP:
                kind = "gate" if label == "inner" else label
                structures.append({"id": f"{team}.{lane}.{kind}", "team": team, "lane": lane, "kind": kind,
                                   **pt(tx(ty(p)))})
    brush = L.BRUSH_TOP + [my(p) for p in L.BRUSH_TOP] + L.BRUSH_MID
    cover = unique([{**pt(q), "w": m(2 * L.BRUSH_HALF[0]), "h": m(2 * L.BRUSH_HALF[1])}
                    for p in brush for q in (p, mx(p))])
    return {
        "id": "district", "name": "District", "layout": "v4", "metresPerPixel": METRES_PER_PIXEL,
        "width": m(W), "height": m(H),
        "walkable": unique(walk),
        "bases": [base("A", L, lambda p: p), base("B", L, mx)],
        # waypoints run from team A's base to team B's base; team B's Drones walk them in reverse
        "lanes": [{"id": k, "waypoints": unique([pt(p) for p in v])} for k, v in lanes.items()],
        "structures": structures,
        "camps": camps,
        "objectives": [{"id": kind, "type": kind, **pt(p)} for (p, kind, _, _) in L.OBJECTIVES],
        "cover": [{"id": i, **c} for i, c in enumerate(cover)],
    }


def backstreet():
    L = BACKSTREET; W, H = L.W, L.H
    mx = lambda p: (W - p[0], p[1])
    walk = capsules(L.LANE, L.LANE_WIDTH, "lane")
    for p in (L.BASE, mx(L.BASE)): walk.append(disc(p, L.BASE_RADIUS, "base"))
    for path in L.LOOPS:
        for q in (path, [mx(p) for p in path]): walk += capsules(q, L.ALLEY_WIDTH, "alley")
    structures = []
    for team, tx in (("A", lambda p: p), ("B", mx)):
        structures.append({"id": f"{team}.core", "team": team, "lane": None, "kind": "core", **pt(tx(L.CORE))})
        for (p, label) in L.NODES:
            kind = "gate" if label == "inner" else label
            structures.append({"id": f"{team}.mid.{kind}", "team": team, "lane": "mid", "kind": kind, **pt(tx(p))})
    cover = unique([{**pt(q), "w": m(2 * L.BRUSH_HALF[0]), "h": m(2 * L.BRUSH_HALF[1])}
                    for p in L.BRUSH for q in (p, mx(p))])
    return {
        "id": "backstreet", "name": "Backstreet", "layout": "v1", "metresPerPixel": METRES_PER_PIXEL,
        "width": m(W), "height": m(H),
        "walkable": unique(walk),
        "bases": [base("A", L, lambda p: p), base("B", L, mx)],
        # The lane as it is drawn, and the Drones' way along it (it starts and ends in front of the Cores).
        "lanes": [{"id": "mid", "waypoints": [pt(p) for p in L.LANE], "route": [pt(p) for p in L.ROUTE]}],
        "structures": structures,
        "camps": [],
        "objectives": [],
        "cover": [{"id": i, **c} for i, c in enumerate(cover)],
    }


def main():
    check = "--check" in sys.argv
    stale = False
    os.makedirs(OUT, exist_ok=True)
    for data in (district(), backstreet()):
        path = os.path.join(OUT, data["id"] + ".json")
        text = json.dumps(data, indent=1) + "\n"
        if check:
            on_disk = open(path).read() if os.path.exists(path) else ""
            if on_disk != text:
                stale = True; print("stale:", path)
        else:
            with open(path, "w") as f: f.write(text)
            print("wrote", os.path.relpath(path, ROOT), f'({len(data["walkable"])} shapes)')
    sys.exit(1 if stale else 0)


if __name__ == "__main__":
    main()
