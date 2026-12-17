#!/usr/bin/env python3
"""District (4v4) layout, version 2: one Core per team, two lanes, alley jungle built from loops (no dead ends),
camps in pockets beside the paths, two contested objectives in the trench.
Outputs docs/maps/district_4v4.png (labelled) and district_4v4_base.png (label-free, for paint-overs)."""
import os, sys
from PIL import Image, ImageDraw, ImageFont
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "docs/maps")
from layout import DISTRICT as L   # coordinates live in layout.py (shared with export_maps.py)
W, H = L.W, L.H
BG, LANE, ALLEY, TRENCH = (16, 18, 28), (66, 70, 90), (48, 52, 68), (40, 66, 86)
A, B, NEUTRAL, BRUSH, TXT = (255, 60, 150), (200, 230, 40), (238, 238, 238), (58, 122, 82), (205, 208, 220)
F = lambda s: ImageFont.load_default(size=s)
mx = lambda p: (W - p[0], p[1]); my = lambda p: (p[0], H - p[1])

def poly(d, pts, w, col):
    d.line(pts, fill=col, width=w, joint="curve")
    for x, y in pts: d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=col)

TOP_LANE, ALLEYS_TOP, ALLEYS_MID, NODES_TOP = L.TOP_LANE, L.ALLEYS_TOP, L.ALLEYS_MID, L.NODES_TOP
CAMPS_TOP, CAMPS_BOTTOM, BRUSH_TOP, BRUSH_MID = L.CAMPS_TOP, L.CAMPS_BOTTOM, L.BRUSH_TOP, L.BRUSH_MID
BX, BY = L.BASE; BW, BH = L.BRUSH_HALF

def draw(labels=True):
    im = Image.new("RGB", (W, H), BG); d = ImageDraw.Draw(im)
    # trench with two objective pits
    poly(d, L.TRENCH, L.TRENCH_WIDTH, TRENCH)
    for (x, y) in L.PITS: d.ellipse((x - L.PIT_RADIUS, y - L.PIT_RADIUS, x + L.PIT_RADIUS, y + L.PIT_RADIUS), fill=TRENCH)
    # camp pockets (drawn before paths so they read as widenings beside them)
    pockets = [c[0] for c in CAMPS_TOP] + [c[0] for c in CAMPS_BOTTOM]
    for p in pockets:
        for q in (p, mx(p)): d.ellipse((q[0] - L.POCKET_RADIUS, q[1] - L.POCKET_RADIUS, q[0] + L.POCKET_RADIUS, q[1] + L.POCKET_RADIUS), fill=ALLEY)
    # pocket links to the nearest path
    for l in L.LINKS:
        for path in (l, [my(p) for p in l]):
            poly(d, path, L.LINK_WIDTH, ALLEY); poly(d, [mx(p) for p in path], L.LINK_WIDTH, ALLEY)
    for path in ALLEYS_TOP:
        for q in (path, [my(p) for p in path]):
            poly(d, q, L.ALLEY_WIDTH, ALLEY); poly(d, [mx(p) for p in q], L.ALLEY_WIDTH, ALLEY)
    for path in ALLEYS_MID:
        poly(d, path, L.ALLEY_WIDTH, ALLEY); poly(d, [mx(p) for p in path], L.ALLEY_WIDTH, ALLEY)
    # lanes and bases
    for lane in (TOP_LANE, [my(p) for p in TOP_LANE]):
        poly(d, lane + [mx(p) for p in reversed(lane)], L.LANE_WIDTH, LANE)
    for (x, col) in ((BX, A), (W - BX, B)):
        d.ellipse((x - L.BASE_RADIUS, BY - L.BASE_RADIUS, x + L.BASE_RADIUS, BY + L.BASE_RADIUS), fill=LANE, outline=col, width=6)
    # cover
    bl = BRUSH_TOP + [my(p) for p in BRUSH_TOP] + BRUSH_MID
    for p in bl:
        for q in {p, mx(p)}: d.rounded_rectangle((q[0] - BW, q[1] - BH, q[0] + BW, q[1] + BH), radius=12, fill=BRUSH, outline=(20, 50, 30), width=3)
    # nodes
    for (p, lab) in NODES_TOP:
        for q, col in ((p, A), (my(p), A), (mx(p), B), (mx(my(p)), B)):
            d.rectangle((q[0] - 22, q[1] - 22, q[0] + 22, q[1] + 22), fill=col, outline=(0, 0, 0), width=3)
            if labels: d.text((q[0], q[1] + (-50 if q[1] < H / 2 else 50)), lab, fill=col, font=F(24), anchor="mm")
    # home areas (healing, shop) and cores
    (HX, HY), HR = L.HOME, L.HOME_RADIUS
    for (x, col) in ((HX, A), (W - HX, B)):
        d.ellipse((x - HR, HY - HR, x + HR, HY + HR), outline=col, width=4)
        if labels: d.text((x, HY), "HOME", fill=col, font=F(22), anchor="mm")
    CX, CY = L.CORE
    for (x, col) in ((CX, A), (W - CX, B)):
        d.regular_polygon((x, CY, 66), 6, fill=col, outline=(0, 0, 0), width=4)
        if labels: d.text((x, CY), "CORE", fill=(0, 0, 0), font=F(26), anchor="mm")
    # camps
    camps = CAMPS_TOP + CAMPS_BOTTOM
    for (p, name, buff, _) in camps:
        for q in (p, mx(p)):
            r = 24; d.polygon([(q[0], q[1] - r), (q[0] + r, q[1]), (q[0], q[1] + r), (q[0] - r, q[1])], fill=NEUTRAL, outline=(0, 0, 0), width=3)
            if labels:
                d.text((q[0], q[1] + 40), name, fill=NEUTRAL, font=F(21), anchor="mm")
                if buff: d.text((q[0], q[1] - 40), buff, fill=(255, 205, 90), font=F(19), anchor="mm")
    for ((x, y), _, name, buff) in L.OBJECTIVES:
        r = 38; d.polygon([(x, y - r), (x + r, y), (x, y + r), (x - r, y)], fill=NEUTRAL, outline=(0, 0, 0), width=4)
        if labels:
            d.text((x, y - 62), name, fill=NEUTRAL, font=F(24), anchor="mm"); d.text((x, y + 62), buff, fill=(255, 205, 90), font=F(19), anchor="mm")
    if labels:
        d.text((W / 2, 52), "DISTRICT  -  4v4  -  layout v4", fill=TXT, font=F(40), anchor="mm")
        d.text((1200, 150), "TOP LANE (solo)", fill=TXT, font=F(26), anchor="mm"); d.text((1200, 1350), "BOTTOM LANE (duo)", fill=TXT, font=F(26), anchor="mm")
        d.text((1272, 750), "TRENCH", fill=TXT, font=F(22), anchor="lm")
        rows = ["One Core per team. Two Defense Nodes per lane; the Core becomes vulnerable when one lane has lost both.",
                "Jungle = two loops per half joined by a cross alley: every path leads on, no dead ends. Camps sit in pockets beside the paths.",
                "Camps per half: three strays = Credits. discs = ESCORT (two discs follow you as sensors). hounds = BITE (attacks slow and burn).",
                "vendor = OVERCLOCK (resource regeneration, faster cooldowns). Buffs drop as pickups, last a limited time, can be stolen.",
                "Trench: walkable link between the lanes. RELAY (top) and WRECKER (bottom) are contested by both teams."]
        out = Image.new("RGB", (W, H + 150), BG); out.paste(im, (0, 0)); d2 = ImageDraw.Draw(out)
        for i, t in enumerate(rows): d2.text((60, H - 20 + i * 30), t, fill=TXT, font=F(23), anchor="lm")
        return out
    return im

if __name__ == "__main__":
    draw(True).save(os.path.join(OUT, "district_4v4.png"))
    b = draw(False); wide = Image.new("RGB", (2667, 1500), BG); wide.paste(b, ((2667 - W) // 2, 0)); wide.save(os.path.join(OUT, "district_4v4_base.png")); print("ok")
