#!/usr/bin/env python3
"""Reads the trace of a film (Build/checks/film.sh: the lines "CYBERLANE trace") and says for every attack and
cast of the frame's actions whether the body showed it and on which frame its clip crossed its marker.

    trace_report.py <name.log> [--from <seconds>] [--ids 11,12] [--all]

One line per action: the body, the action, its release, the clip the director asked for while the action was the
body's, the largest weight that clip reached, and how far the marker's crossing lay from the release (in
milliseconds and in frames of the film). Ends with a count: actions, overtaken (another action took the body
before the release), shown (the clip's weight rose above 0.5), on the frame (the marker crossed on the first
frame at or after the release). Exit status 1 with --all when one is neither overtaken nor on its frame.
"""
import collections
import json
import os
import re
import sys

args = sys.argv[1:]
log = args[0]
since = float(args[args.index("--from") + 1]) if "--from" in args else 0.0
ids = set(map(int, args[args.index("--ids") + 1].split(","))) if "--ids" in args else None
data = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../Content/Data/figures.json")))
models = {}
for group in ("operatives", "units", "structures"):
    models.update(data[group])

line_re = re.compile(r"trace t=([\d.]+) frame=(\d+) id=(\d+) (\S+) action=(\S+) serial=(\d+) release=([\d.]+) combo=(-?\d+) reach=([\d.]+) speed=([\d.]+) wish=(\S+)@([\d.]+)([tl]) \|(.*)")
rows = collections.defaultdict(list)
for line in open(log):
    m = line_re.search(line)
    if not m:
        continue
    t = float(m.group(1))
    if t < since:
        continue
    body = int(m.group(3))
    if ids and body not in ids:
        continue
    tracks = []
    for part in m.group(14).split():
        name, rest = part.split("@")
        time, weight = rest.split("*")
        tracks.append((name, float(time), float(weight)))
    rows[body].append(dict(t=t, model=m.group(4), action=m.group(5), serial=int(m.group(6)), release=float(m.group(7)),
                           combo=int(m.group(8)), reach=float(m.group(9)), wish=m.group(11), wish_time=float(m.group(12)), tracks=tracks))


# Figures.md 4.9: fire and hit marker per figure; an attack's variants strike where the base clip does.
SYNC = {"afk": (0.2, 0.25), "halo": (0.2, 0.25), "hush": (0.2, 0.25), "lux": (0.2, 0.22), "magpie": (0.2, 0.25), "mvp": (0.2, 0.25),
        "oma": (0.2, 0.22), "opal": (0.2, 0.25), "sudo": (0.2, 0.2), "volty": (0.24, 0.26)}


def marker(model, clip):
    if model in SYNC and clip.startswith("attack_"):
        return SYNC[model][1 if clip.startswith("attack_melee") else 0]
    info = models[model]["clips"].get(clip, {})
    marks = info.get("markers", {})
    for name in ("fire", "hit", "cast", "go"):
        if name in marks:
            return marks[name]
    return None


total = shown = on_frame = overtaken = 0
for body in sorted(rows):
    frames = rows[body]
    step = min((b["t"] - a["t"] for a, b in zip(frames, frames[1:]) if b["t"] > a["t"]), default=1 / 30)
    actions = collections.OrderedDict()
    for f in frames:
        if f["action"] in ("attack", "cast", "dash") and f["release"] >= frames[0]["t"] + 0.3 and f["release"] <= frames[-1]["t"] - 0.3:
            actions.setdefault((f["action"], f["serial"], f["release"]), []).append(f)
    for (kind, serial, release), own in actions.items():
        model = own[0]["model"]
        # The frames on which this action was the body's, and the clip the director asked for on them.
        playing = [f for f in own if f["wish"].startswith(("attack", "cast", "dash"))]
        total += 1
        if not playing:
            print("%4d %-12s %-6s #%-3d release %8.3f  NOT SHOWN (the director asked for %s)" % (body, model, kind, serial, release, own[0]["wish"]))
            continue
        clip = playing[0]["wish"]
        mark = marker(model, clip)
        peak = max((w for f in playing for n, _, w in f["tracks"] if n == model + clip), default=0.0)
        crossed = next((f["t"] for f in playing if mark is not None and f["wish_time"] >= mark - 1e-4), None)
        if crossed is None and playing[-1]["t"] < release + 1e-6:
            # Another action took the body before this one's release (two casts within a tenth of a second).
            overtaken += 1
            print("%4d %-12s %-6s #%-3d release %8.3f  %-16s overtaken by the next action %.0f ms before its release" % (body, model, kind, serial, release, clip, (release - playing[-1]["t"]) * 1000))
            continue
        visible = peak > 0.5
        shown += visible
        late = None if crossed is None else crossed - release
        good = late is not None and -1e-4 <= late < step + 1e-4
        on_frame += good and visible
        print("%4d %-12s %-6s #%-3d release %8.3f  %-16s peak weight %.2f  marker %s crossed %s%s" % (
            body, model, kind, serial, release, clip, peak, "%.2f" % mark if mark is not None else "none",
            "never" if late is None else "%+.0f ms (%+.1f frames)" % (late * 1000, late / step), "" if good and visible else "   <<<"))
print("%d actions, %d overtaken before their release, %d shown, %d with the marker on the release's frame" % (total, overtaken, shown, on_frame))
if "--all" in args and on_frame + overtaken != total:
    sys.exit(1)
