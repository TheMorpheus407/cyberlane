#!/usr/bin/env python3
"""Measures from the delivered GLBs how each model walks: the gait the Figures module plants feet with.

    measure_stride.py <model.glb> [clip]      one model, printed (clip: run or move, whichever the file has)
    measure_stride.py --all                   every Operative and unit; prints the table and writes
                                              Build/figures_gait.json (write_figure_data.py puts it into figures.json)

A walk clip plays in place: while a foot stands, it travels backwards under the body at the speed the body is
meant to move forwards. The script evaluates the clip from the file alone (node hierarchy, linear and step
samplers, the same reading as import_figures.py) and follows every joint in the model's space (glTF: metres, y up,
+z the front).

A leg is a chain below the joint that carries the legs (hips, pelvis, body): upper, lower, foot, and what hangs on
the foot (toes). A foot stands while it or its toes are within a band of their lowest height and it travels
backwards. For each stance of the clip: when it begins and ends, where the foot joint is at both moments (x, z),
and so the ground it covers and the speed that holds it still on the ground. A model's planted speed is the mean
over its stances. `reach` is how much longer the stride can be made before a leg is straight (with the body let
down by DROP leg lengths), the bound of the stride scale at run time.
"""
import glob
import json
import os
import struct
import sys

import numpy as np

STEPS = 240        # samples per cycle
DROP = 0.10        # how far the body may be let down for a longer stride, in leg lengths (Anim/FootPlant.cpp uses the same)
STRAIGHT = 0.97    # a leg is bent to at most this share of its length, so that a knee never locks (FootPlant.cpp: kStraight)

COMPONENTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
TYPES = {5120: "b", 5121: "B", 5122: "h", 5123: "H", 5125: "I", 5126: "f"}


def read_glb(path):
    with open(path, "rb") as f:
        f.read(12)
        n, _ = struct.unpack("<II", f.read(8))
        doc = json.loads(f.read(n))
        n, _ = struct.unpack("<II", f.read(8))
        blob = f.read(n)
    return doc, blob


def accessor(doc, blob, index):
    a = doc["accessors"][index]
    view = doc["bufferViews"][a["bufferView"]]
    width = COMPONENTS[a["type"]]
    dtype = np.dtype("<" + TYPES[a["componentType"]])
    start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = view.get("byteStride", 0) or dtype.itemsize * width
    raw = np.frombuffer(blob, dtype=np.uint8, count=stride * (a["count"] - 1) + dtype.itemsize * width, offset=start)
    if stride == dtype.itemsize * width:
        out = raw.view(dtype).reshape(a["count"], width)
    else:
        out = np.stack([raw[i * stride:i * stride + dtype.itemsize * width].view(dtype) for i in range(a["count"])])
    return out.astype(np.float64)


def quat_matrix(q):
    x, y, z, w = q / np.linalg.norm(q)
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def trs(t, q, s):
    m = np.eye(4)
    m[:3, :3] = quat_matrix(q) * s
    m[:3, 3] = t
    return m


def slerp(a, b, f):
    d = float(np.dot(a, b))
    if d < 0:
        b, d = -b, -d
    if d > 0.9995:
        return a + (b - a) * f
    th = np.arccos(d)
    return (np.sin((1 - f) * th) * a + np.sin(f * th) * b) / np.sin(th)


class Clip:
    def __init__(self, doc, blob, name):
        self.doc = doc
        self.nodes = doc["nodes"]
        self.parent = {}
        for i, n in enumerate(self.nodes):
            for c in n.get("children", []):
                self.parent[c] = i
        anim = next(a for a in doc["animations"] if a["name"] == name)
        self.tracks = {}
        self.length = 0.0
        for ch in anim["channels"]:
            s = anim["samplers"][ch["sampler"]]
            times = accessor(doc, blob, s["input"])[:, 0]
            values = accessor(doc, blob, s["output"])
            if len(values) != len(times):   # a sampler with more values than key times (the Core's): one per key
                values = values[:len(times)]
            self.tracks[(ch["target"]["node"], ch["target"]["path"])] = (times, values, s.get("interpolation", "LINEAR"))
            self.length = max(self.length, float(times[-1]))

    def value(self, node, path, t, rest):
        track = self.tracks.get((node, path))
        if track is None:
            return rest
        times, values, mode = track
        if t <= times[0]:
            return values[0]
        if t >= times[-1]:
            return values[-1]
        i = int(np.searchsorted(times, t, side="right")) - 1
        f = (t - times[i]) / (times[i + 1] - times[i])
        if mode == "STEP":
            return values[i]
        return slerp(values[i], values[i + 1], f) if path == "rotation" else values[i] + (values[i + 1] - values[i]) * f

    def rest_world(self):
        saved, self.tracks = self.tracks, {}
        out = self.world(0.0)
        self.tracks = saved
        return out

    def world(self, t):
        local = []
        for i, n in enumerate(self.nodes):
            if "matrix" in n:
                local.append(np.array(n["matrix"], dtype=float).reshape(4, 4).T)
                continue
            local.append(trs(self.value(i, "translation", t, np.array(n.get("translation", [0, 0, 0]), dtype=float)),
                             self.value(i, "rotation", t, np.array(n.get("rotation", [0, 0, 0, 1]), dtype=float)),
                             self.value(i, "scale", t, np.array(n.get("scale", [1, 1, 1]), dtype=float))))
        out = [None] * len(self.nodes)

        def solve(i):
            if out[i] is None:
                out[i] = local[i] if i not in self.parent else solve(self.parent[i]) @ local[i]
            return out[i]
        return np.stack([solve(i)[:3, 3] for i in range(len(self.nodes))])


def legs_of(doc, clip, joints, pos):
    """Chains upper > lower > foot (> toes ...) whose end comes near the floor and swings: [(pelvis, [joints...])]."""
    nodes, parent = doc["nodes"], clip.parent
    name = lambda j: nodes[j].get("name", str(j))
    height = pos[:, :, 1].max() - min(0.0, pos[:, :, 1].min())
    chains = []
    for j in joints:
        if any(k in joints for k in nodes[j].get("children", [])) or name(j).startswith("socket"):
            continue
        chain = [j]
        while chain[0] in parent and parent[chain[0]] in joints:
            chain.insert(0, parent[chain[0]])
        low = pos[:, j, 1].min()
        swing = pos[:, j, 2].max() - pos[:, j, 2].min()
        if low <= 0.25 * height and swing >= 0.04 * height and len(chain) >= 4:
            chains.append((low, chain))
    if len(chains) < 2:
        return []
    # The carrier: the deepest joint that all those chains pass through (hips, pelvis, body).
    depth = 0
    while all(len(c) > depth + 1 for _, c in chains) and len({c[depth] for _, c in chains}) == 1:
        depth += 1
    best = {}
    for low, chain in chains:
        leg = chain[depth:]
        if len(leg) < 3 or len(leg) > 4:   # upper, lower, foot and at most toes; a cane's tip hangs on a longer chain
            continue
        # Several ends below one upper joint (a helper bone beside the shin): the one that comes lowest is the leg.
        if leg[0] not in best or low < best[leg[0]][0]:
            best[leg[0]] = (low, chain[depth - 1], leg)
    return [(carrier, leg) for _, carrier, leg in best.values()]


def measure(path, clip_name=None):
    doc, blob = read_glb(path)
    names = [a["name"] for a in doc["animations"]]
    clip_name = clip_name or ("run" if "run" in names else "move" if "move" in names else None)
    if clip_name is None:
        return None
    clip = Clip(doc, blob, clip_name)
    nodes = doc["nodes"]
    name = lambda j: nodes[j].get("name", str(j))
    joints = sorted({j for s in doc.get("skins", []) for j in s["joints"]})
    dt = clip.length / STEPS
    pos = np.stack([clip.world(i * dt) for i in range(STEPS)])   # [step, node, xyz]
    vel = (np.roll(pos, -1, axis=0) - np.roll(pos, 1, axis=0)) / (2 * dt)
    height = float(pos[:, joints, 1].max())
    band = 0.014 * height + 0.004
    legs = []
    for carrier, chain in legs_of(doc, clip, set(joints), pos):
        upper, lower, foot = chain[0], chain[1], chain[2]
        contact = chain[2:]
        # The floor of a joint is the height it keeps when low (a lone sample below it, a key gone astray, is not it).
        ground = np.min(np.stack([pos[:, k, 1] - np.percentile(pos[:, k, 1], 5) for k in contact]), axis=0)
        standing = (ground < band) & (vel[:, foot, 2] < 0)
        # Stretches of standing, cyclic; gaps of up to 40 ms are closed (one stray key), short flickers dropped.
        gap = max(4, int(0.04 / dt))
        runs = []
        if standing.all():
            continue
        start = int(np.argmin(standing))  # a sample that is not standing: stretches do not wrap around it
        order = [(start + k) % STEPS for k in range(STEPS)]
        k = 0
        while k < STEPS:
            if standing[order[k]]:
                e = k
                while e + 1 < STEPS and (standing[order[e + 1]] or standing[order[e + 2:e + 2 + gap]].any()):
                    e += 1
                while not standing[order[e]]:
                    e -= 1
                if e - k >= STEPS * 0.06:
                    runs.append((order[k], order[e], e - k))
                k = e + 1
            else:
                k += 1
        length = float(np.linalg.norm(pos[0, upper] - pos[0, lower]) + np.linalg.norm(pos[0, lower] - pos[0, foot]))
        stances = []
        for a, b, n in runs:
            down, up = pos[a, foot], pos[b, foot]
            covered = float(np.hypot(down[0] - up[0], down[2] - up[2]))
            stances.append({"from": round(a * dt, 4), "to": round((a + n) * dt, 4), "down": [round(float(down[0]), 4), round(float(down[2]), 4)],
                            "up": [round(float(up[0]), 4), round(float(up[2]), 4)], "covered": round(covered, 4),
                            "speed": round(covered / (n * dt), 3), "_a": a, "_b": b})
        if stances:
            legs.append({"upper": name(upper), "lower": name(lower), "foot": name(foot), "carrier": name(carrier), "length": round(length, 4),
                         "rest": [round(float(v), 4) for v in clip.rest_world()[foot]], "stances": stances, "_upper": upper, "_foot": foot})
    # A stretch far shorter than the model's others, or at another speed, is not a stance: it is a place where the
    # delivered clip has stray keys (the siege Drone's left hind leg in the first third of its clip).
    every = [s for leg in legs for s in leg["stances"]]
    if every:
        span = float(np.median([s["to"] - s["from"] for s in every]))
        pace = float(np.median([s["speed"] for s in every]))
        for leg in legs:
            odd = [s for s in leg["stances"] if s["to"] - s["from"] < 0.6 * span or abs(s["speed"] - pace) > 0.35 * pace]
            if odd:
                print("  note: %s %s: %d stretch(es) dropped as stray keys: %s" % (os.path.basename(path), leg["foot"], len(odd),
                      ", ".join("%.3f-%.3f s" % (s["from"], s["to"]) for s in odd)), file=sys.stderr)
            leg["stances"] = [s for s in leg["stances"] if s not in odd]
        legs = [leg for leg in legs if leg["stances"]]
    if not legs:
        return {"file": path, "clip": clip_name, "length": round(clip.length, 4), "legs": [], "planted": 0.0, "reach": 1.0}
    all_stances = [s for leg in legs for s in leg["stances"]]
    time = sum(s["to"] - s["from"] for s in all_stances)
    planted = sum(s["covered"] for s in all_stances) / time
    # How far the stride can be scaled before a leg is straight at the ends of a stance, the body let down by DROP leg lengths.
    def fits(scale):
        for leg in legs:
            for s in leg["stances"]:
                centre = (np.array(s["down"]) + np.array(s["up"])) / 2
                for at, point in ((s["_a"], np.array(s["down"])), (s["_b"], np.array(s["up"]))):
                    hip = pos[at, leg["_upper"]].copy()
                    hip[1] -= DROP * leg["length"]
                    target = centre + scale * (point - centre)
                    if np.linalg.norm(hip - np.array([target[0], pos[at, leg["_foot"], 1], target[1]])) > STRAIGHT * leg["length"]:
                        return False
        return True
    lo, hi = 0.5, 3.0
    if not fits(lo):
        hi = lo
    else:
        for _ in range(24):
            mid = (lo + hi) / 2
            lo, hi = (mid, hi) if fits(mid) else (lo, mid)
    for leg in legs:
        del leg["_upper"], leg["_foot"]
        for s in leg["stances"]:
            del s["_a"], s["_b"]
    return {"file": path, "clip": clip_name, "length": round(clip.length, 4), "height": round(height, 3), "planted": round(planted, 3),
            "stride": round(planted * clip.length, 3), "reach": round(max(0.7, lo), 3), "legs": legs}


def show(result):
    print("%s  clip %s  %.3f s" % (result["file"], result["clip"], result["length"]))
    for leg in result["legs"]:
        for s in leg["stances"]:
            print("  %-14s stands %.3f - %.3f s (%2.0f %%)  covers %.3f m  planted %5.2f m/s   leg %.2f m"
                  % (leg["foot"], s["from"], s["to"], 100 * (s["to"] - s["from"]) / result["length"], s["covered"], s["speed"], leg["length"]))
    print("  planted speed %.2f m/s, %.2f m per cycle, stride can grow %.2f times" % (result["planted"], result.get("stride", 0), result["reach"]))


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.normpath(os.path.join(here, "..", "..", ".."))
    if "--all" in sys.argv:
        files = sorted(glob.glob(os.path.join(repo, "art/models/operatives/*/")))
        files = [os.path.join(d, os.path.basename(d.rstrip("/")) + ".glb") for d in files]
        files = [f for f in files if os.path.isfile(f)] + sorted(glob.glob(os.path.join(repo, "art/models/field/units/*.glb")))
        table = json.load(open(os.path.join(repo, "art/models/operatives/operatives_table.json")))["figures"]
        units = json.load(open(os.path.join(repo, "art/models/units_table.json")))
        out = {"_doc": "Written by unreal/Cyberlane/Build/measure_stride.py --all from the delivered GLBs; do not edit. Metres, glTF axes "
                       "(x, z of the foot joint; +z the front). planted: the ground speed that holds the standing feet still at rate 1."}
        print("%-14s %-5s %6s %8s %8s %6s %6s  %s" % ("model", "clip", "length", "planted", "table", "ratio", "reach", "stance share per foot"))
        for f in files:
            mid = os.path.splitext(os.path.basename(f))[0]
            r = measure(f)
            if r is None:
                continue
            r["file"] = os.path.relpath(f, repo)
            told = table.get(mid, {}).get("runSpeed") or units.get(mid, {}).get("speed") or 0
            r["table"] = told
            out[mid] = r
            share = ", ".join("%s %.0f %%" % (leg["foot"], 100 * sum(s["to"] - s["from"] for s in leg["stances"]) / r["length"]) for leg in r["legs"])
            print("%-14s %-5s %6.3f %8.2f %8.2f %6.2f %6.2f  %s" % (mid, r["clip"], r["length"], r["planted"], told, r["planted"] / told if told else 0, r["reach"], share or "no legs"))
        json.dump(out, open(os.path.join(here, "figures_gait.json"), "w"), indent=1, sort_keys=True)
        return
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if not args:
        print(__doc__)
        sys.exit(2)
    show(measure(args[0], args[1] if len(args) > 1 else None))


if __name__ == "__main__":
    main()
