# Picks full frames out of a dumped tape (record.ts --dump 1 --out tmp/tape/k.tape.jsonl) for the seam mapping test:
# one per screen and per part of the interface. Writes native/tests/client/tapes/skirmish.frames.jsonl and, packed and
# The test pins numbers of these very frames (seamFrame.test.cpp): after writing new samples its expectations are
# to be read again; a tape recorded anew does not need new samples.
# committed, skirmish.frames.jsonl.xz (a test unpacks it on first use: native/tests/client/seamTapeFile.cpp).
# usage: python3 port/client/samples.py
import json, subprocess
want = {}
def take(name, d):
    if name not in want: want[name] = d
for l in open("tmp/tape/k.frames.jsonl"):
    d = json.loads(l); fr = d["frame"]
    take("screen:" + fr["screen"], d)
    oe = fr.get("orderEditor")
    if oe and oe.get("open"): take("orderEditor", d)
    s = fr.get("shop")
    if s and s.get("open"):
        take("shop", d)
        if s.get("phase") != "idle": take("shopBusy", d)
        if any(p.get("kind") != "empty" for p in s.get("sheet", {}).get("programSlots", [])): take("shopProgram", d)
        # The row images (interface.ts sheetArt): a starter drawer open, and an equipped Program.
        if any(p.get("kind") == "empty" and p.get("open") for p in s.get("sheet", {}).get("programSlots", [])): take("shopStarters", d)
        if any(p.get("kind") != "empty" for p in s.get("sheet", {}).get("programSlots", [])): take("shopEquipped", d)
    e = fr.get("editor")
    if e and e.get("view") == "EditorList": take("editorList", d)
    if e and e.get("view") == "EditorProgram": take("editorProgram", d)
    h = fr.get("hud")
    if h:
        if h["scoreboard"]: take("scoreboard", d)
        if h["recap"]: take("recap", d)
        if h["banner"]: take("banner", d)
        if h["killFeed"]: take("killFeed", d)
        if len(h["numbers"]) >= 3: take("numbers", d)
    a = fr.get("audio")
    if a and a["sounds"] and a["lines"]: take("audioLine", d)
    if a and len(a["loops"]) >= 2 and a["subtitles"]: take("audioLoops", d)
    if len(fr.get("events", [])) >= 4: take("events", d)
    if any(e.get("predicted") for e in fr.get("entities", [])): take("predicted", d)
    if fr.get("zones"): take("zones", d)
with open("native/tests/client/tapes/skirmish.frames.jsonl", "w") as f:
    for name, d in want.items(): f.write(json.dumps({"what": name, "f": d["f"], "frame": d["frame"]}) + "\n")
subprocess.run("xz -9 -c native/tests/client/tapes/skirmish.frames.jsonl > native/tests/client/tapes/skirmish.frames.jsonl.xz", shell=True, check=True)
print(list(want.keys()))
