#!/usr/bin/env python3
"""The input script of one player of a whole match in the local network (pair.sh plays it on two machines).

  pair_script.py <host|guest> <list|address> [--minutes 10.5] [--figure sudo] [--seat N] [--sound]

Both players act by the match's clock, so their logs line up: each buys three Programs and an Augment, fights up the
top lane toward the other team (the two humans meet in the middle when they sit in opposite teams), casts every ten
seconds, walks alone into the other team's gate once (the host at 3:20, the guest at 6:20: a death and a respawn),
buys again at home, and writes `compare` lines (InputScript.cpp) every 15 s, with the scoreboard held every minute.
After --minutes the host leaves through the match's menu, which ends the game; the guest waits for the notice.

pair.sh fills in @ADDRESS@ (the host's address), @FIELD@ (the pixel of the address field) and @GAME@ (the label of
the hosted game in the list).
"""
import argparse

p = argparse.ArgumentParser()
p.add_argument("role", choices=["host", "guest"])
p.add_argument("join", choices=["list", "address"])
p.add_argument("--minutes", type=float, default=10.5)
p.add_argument("--figure", default="")
p.add_argument("--seat", type=int, default=None, help="guest: the seat to take (1 = beside the host); none: the seat the server gave")
p.add_argument("--west", action="store_true", help="this player's team plays from the west (team A); default: host west, guest east")
p.add_argument("--east", action="store_true")
p.add_argument("--intent", action="store_true", help="guest by address: the join as the intent the menu sends, without the field (the field's pixel is that of interface scale 2)")
p.add_argument("--nofollow", action="store_true", help="the camera stays where the match put it (a game without a window lost its device at far camera jumps, which a followed respawn is)")
p.add_argument("--solo", action="store_true", help="host: no game in the network, the menu's Play against bots (a soak run of one machine)")
a = p.parse_args()

host = a.role == "host"
west = a.west or (host and not a.east) or (not host and a.seat is not None and a.seat < 4 and not a.east)
end = int(a.minutes * 60)
die_at = 200 if host else 380      # the walk into the other team's gate
back_at = die_at + 100             # at home again after the respawn: shop, then back to the lane
out = []


def line(at, text):
    out.append(f"{at:.1f} {text}")


def mx(x):  # a map point of the west team's way, mirrored for the east team
    return x if west else 240 - x


def compare(tag, board=False, still=False):
    line(0.0, f"compare {tag}")
    if board or still:
        line(0.2, "key Tab down")
        line(0.7, f"compare {tag}-board")
        if still:
            line(0.8, f"shot {tag}")
        line(1.3, "key Tab up")


def shop(rows, tag, base=0.0):
    line(base + 0.2, "key P tap")
    at = base + 0.8
    for row in rows:
        if row.startswith("starter:"):
            line(at, f"shop toggle slot:{row.split(':')[1]}")
            at += 0.3
        line(at, f"shop up {row}")
        at += 0.4
    line(at + 0.3, f"shot {tag}")
    line(at + 1.0, "key P tap")
    line(at + 1.4, f"compare {tag}")


line(0.0, "wait home")
line(2.0, f"shot {a.role}-home")
if host and a.solo:
    line(3.0, "key Enter tap")
elif host:
    line(2.5, "press Host a game")
    line(0.0, "wait lan hosting")
    line(0.0, "wait room")
    if a.figure:
        line(0.5, f"figure {a.figure}")
    line(2.0, "shot host-room-alone")
    line(0.0, "wait humans 2")
    line(6.0, "shot host-room-two")
    line(0.0, "wait connected")
    line(1.5, "press Start match")
else:
    if a.join == "list":
        line(0.0, "wait games 1")
        line(1.0, "shot guest-list")
        line(0.0, "wait connected")
        line(1.0, "press @GAME@")
    else:
        if a.intent:
            line(2.5, "lan join @ADDRESS@")
        else:
            line(2.2, "click @FIELD@")
            line(2.5, "type @ADDRESS@")
            line(3.0, "shot guest-typed")
            line(0.0, "wait connected")
            line(1.0, "press Connect")
    line(0.0, "wait lan joined")
    line(0.0, "wait room")
    if a.seat is not None:
        line(0.3, f"seat {a.seat}")
    if a.figure:
        line(0.8, f"figure {a.figure}")
    line(3.0, "shot guest-room")
line(0.0, "wait loading")
line(1.0, f"shot {a.role}-loading")
line(0.0, "wait match")
if not a.nofollow:
    line(0.3, "key SpaceBar down")
# The engine's own frame chart over the whole match: its summary (frames, average, hitches) lands in the game's log.
line(0.5, "exec StartFPSChart")
line(0.0, "wait clock 2")
shop(["starter:0:needle", "starter:1:sweep", "starter:2:ripple", "stat:chassis"], "shop-start")
line(0.0, "wait clock 10")
compare("t0010", still=True)
line(1.6, f"fight {mx(118)} 25")

t = 15
while t < end:
    line(0.0, f"wait clock {t}")
    walking_in = die_at <= t < back_at
    if t % 15 == 0:
        compare(f"t{t:04d}", board=t % 60 == 0, still=t % 120 == 0 or t in (die_at + 45, die_at + 60, back_at + 30))
    if t == die_at:
        # Alone to the other team's top gate, past its outer Node: a plain walk order, no fight.
        line(1.5, f"walk {mx(187)} 31.2")
    elif t == back_at:
        shop(["stat:weapon", "stat:integrity", "stat:fireRate"], "shop-again", 1.5)
        line(9.0, f"fight {mx(118)} 25")
    elif not walking_in and t >= 40 and t % 10 == 0:
        at = 1.5
        for key in "QWE":
            # Aimed at the ground toward the other team: `over enemy` takes the nearest enemy the frame lists, which
            # may stand in the other lane, and a cast out of range walks there first.
            line(at, f"beside {5 if west else -5} 0")
            line(at + 0.1, f"key {key} down")
            line(at + 0.4, f"key {key} up")
            at += 1.0
        line(at, f"fight {mx(124)} 25")
    t += 5

line(0.0, f"wait clock {end}")
compare("end", still=True)
line(1.8, "exec StopFPSChart")
if host:
    if not a.nofollow:
        line(2.0, "key SpaceBar up")
    line(2.3, "key Escape tap")
    line(3.3, "shot host-match-menu")
    line(0.0, "wait connected")
    line(1.5, "press Leave match")
    line(0.0, "wait home")
    line(1.5, "shot host-home-after")
    line(2.5, "quit")
else:
    if not a.nofollow:
        line(2.0, "key SpaceBar up")
    line(0.0, "wait lan notice")
    line(1.0, "shot guest-host-ended")
    line(2.0, "quit")
print("\n".join(out))
