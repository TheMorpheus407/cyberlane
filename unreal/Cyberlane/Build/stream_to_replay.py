#!/usr/bin/env python3
"""Turns a stream of the oracle (one seat's views of a recorded match, port/oracle/README.md) into the small file
the stand-in client of the Unreal game plays back (CyberlaneGame/Private/Replay/CyberlaneStreamClient.cpp).

    stream_to_replay.py <match.seatN.stream.jsonl[.xz]> <out.replay.jsonl>

A stream holds every view in full (30 kB a window, 250 MB for fourteen minutes); the stand-in needs where things
are, what they are, how hurt they are and the beats that start an action. One JSON object per line:

  {"replay":1,"match","map","mode","seat","team","teamSize","seats","tickRate","windowTicks","figures":[per seat]}
  {"t":tick,"self":id,
   "u":[[id,kind,subtype,team,seat,x,y,radius,integrity,maxIntegrity,shield,targetId,castProgram,castKind,lane,
         castTicksLeft],...],     castTicksLeft: -1 without a cast
   "s":[[id,mapId,kind,team,lane,x,y,radius,attackRange,status,visible,integrity,maxIntegrity,targetId],...],
   "e":[[type,tick,a,b,x,y,text,number],...],     attack: a attacker, b target; cast: a caster, b target, text
                                                   program, number wind-up ticks, then the aim word as a ninth
                                                   field; damage: a target, b attacker, text program, number amount; death: a entity; kill: a victim seat, b killer seat;
                                                   structure: a id, text what happened
   "p":[[seat,entityId,alive,kills,deaths,assists],...],
   "o":[[id,type,x,y,radius,up,owner],...]}

The figures follow the server's rule for seats without a human (packages/server/src/room.ts figures()): the order of
FIGURES, one after the other.
"""
import json
import lzma
import sys

FIGURES = ["lux", "hush", "magpie", "halo", "afk", "oma", "opal", "volty", "mvp", "sudo"]
src, dst = sys.argv[1:3]
opener = lzma.open if src.endswith(".xz") else open


def r(v, digits=3):
    return round(float(v), digits) if v is not None else 0


with opener(src, "rt") as f, open(dst, "w") as out:
    head = json.loads(f.readline())
    h = head["header"]
    seat = head["seat"]
    write = lambda o: out.write(json.dumps(o, separators=(",", ":")) + "\n")
    write({"replay": 1, "match": h["name"], "map": h["map"], "mode": h["mode"], "seat": seat,
           "team": "A" if seat < h["teamSize"] else "B", "teamSize": h["teamSize"], "seats": h["seats"],
           "tickRate": h["tickRate"], "windowTicks": h["windowTicks"],
           "figures": [FIGURES[k % len(FIGURES)] for k in range(h["seats"])]})
    windows = 0
    for line in f:
        v = json.loads(line)["view"]
        units = []
        for e in v["entities"]:
            cast = e.get("casting") or {}
            units.append([e["id"], e["kind"], e.get("subtype") or "", e["team"], e.get("seat", -1), r(e["x"]), r(e["y"]),
                          r(e.get("radius", 0.5)), r(e.get("integrity", 0), 1), r(e.get("maxIntegrity", 0), 1), r(e.get("shield", 0), 1),
                          e["targetId"] if e.get("targetId") is not None else -1, cast.get("program") or "", cast.get("kind") or "",
                          e.get("lane") or "", cast.get("ticksLeft", -1) if cast else -1])
        structures = [[s["id"], s["mapId"], s["kind"], s["team"], s.get("lane") or "", r(s["x"]), r(s["y"]), r(s["radius"]),
                       r(s.get("attackRange", 0)), s["status"], 1 if s.get("visible") else 0, r(s.get("integrity") or 0, 1),
                       r(s.get("maxIntegrity") or 0, 1), s["targetId"] if s.get("targetId") is not None else -1] for s in v["structures"]]
        events = []
        for e in v["events"]:
            t = e["type"]
            if t == "attack":
                events.append([t, e["tick"], e["attacker"], e["target"] if e.get("target") is not None else -1, 0, 0, "", 0])
            elif t == "cast":
                events.append([t, e["tick"], e["caster"], e["target"] if e.get("target") is not None else -1, r(e.get("x") or 0), r(e.get("y") or 0),
                               e.get("program") or "", e.get("windup") or 0, e.get("aim") or ""])
            elif t == "damage":
                events.append([t, e["tick"], e.get("target", -1), e["attacker"] if e.get("attacker") is not None else -1, 0, 0, e.get("program") or "", r(e.get("amount", 0), 1)])
            elif t in ("death", "respawn"):
                events.append([t, e["tick"], e.get("entity", -1), -1, 0, 0, "", 0])
            elif t == "kill":
                events.append([t, e["tick"], e.get("victimSeat", -1), e.get("killerSeat", -1), 0, 0, "", 0])
            elif t == "structure":
                events.append([t, e["tick"], e.get("id", e.get("structure", -1)), -1, 0, 0, str(e.get("status", e.get("event", ""))), 0])
        players = [[p["seat"], p["entityId"], 1 if p.get("alive") else 0, p.get("kills", 0), p.get("deaths", 0), p.get("assists", 0)] for p in v["players"]]
        objectives = [[o["id"], o["type"], r(o["x"]), r(o["y"]), r(o["radius"]), 1 if o.get("up") else 0, o.get("owner") or ""] for o in v.get("objectives", [])]
        write({"t": v["tick"], "self": v["self"]["id"], "u": units, "s": structures, "e": events, "p": players, "o": objectives})
        windows += 1
print("%s: %d windows" % (dst, windows))
