#!/usr/bin/env python3
"""Draws the Backstreet layout proposal as labelled diagrams (docs/maps/*.png). The coordinates live in layout.py,
shared with export_maps.py, which writes the map format of the rules core. (district() below is the superseded
first District sketch and is not called; the current District is drawn by draw_district.py.)"""
import os
from PIL import Image, ImageDraw, ImageFont
from layout import BACKSTREET as L
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "docs/maps")
BG, LANE, ALLEY, TRENCH = (16, 18, 28), (62, 66, 84), (44, 47, 62), (38, 60, 78)
A, B, NEUTRAL, BRUSH, TXT = (255, 60, 150), (200, 230, 40), (235, 235, 235), (60, 120, 80), (200, 204, 215)
F = lambda s: ImageFont.load_default(size=s)

def poly(d, pts, w, col):
    d.line(pts, fill=col, width=w, joint="curve")
    for x, y in pts: d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=col)
def node(d, x, y, col, label):
    d.rectangle((x - 20, y - 20, x + 20, y + 20), fill=col, outline=(0, 0, 0), width=3); d.text((x, y - 48), label, fill=col, font=F(24), anchor="mm")
def core(d, x, y, col, label):
    d.regular_polygon((x, y, 62), 6, fill=col, outline=(0, 0, 0), width=4); d.text((x, y), label, fill=(0, 0, 0), font=F(26), anchor="mm")
def base(d, x, y, r, col):
    d.ellipse((x - r, y - r, x + r, y + r), fill=LANE, outline=col, width=5)
def camp(d, x, y, label, big=False):
    r = 34 if big else 22
    d.polygon([(x, y - r), (x + r, y), (x, y + r), (x - r, y)], fill=NEUTRAL, outline=(0, 0, 0), width=3)
    d.text((x, y + r + 20), label, fill=NEUTRAL, font=F(22), anchor="mm")
def brush(d, x, y, w=90, h=44):
    d.rounded_rectangle((x - w / 2, y - h / 2, x + w / 2, y + h / 2), radius=14, fill=BRUSH, outline=(20, 50, 30), width=3)
def legend(d, x, y, rows):
    for i, (kind, text) in enumerate(rows):
        yy = y + i * 40
        if kind == "node": d.rectangle((x, yy - 12, x + 24, yy + 12), fill=TXT)
        elif kind == "core": d.regular_polygon((x + 12, yy, 15), 6, fill=TXT)
        elif kind == "camp": d.polygon([(x + 12, yy - 14), (x + 26, yy), (x + 12, yy + 14), (x - 2, yy)], fill=NEUTRAL)
        elif kind == "brush": d.rounded_rectangle((x - 6, yy - 11, x + 30, yy + 11), radius=7, fill=BRUSH)
        elif kind == "lane": d.line((x - 6, yy, x + 30, yy), fill=LANE, width=14)
        elif kind == "alley": d.line((x - 6, yy, x + 30, yy), fill=ALLEY, width=8)
        elif kind == "trench": d.line((x - 6, yy, x + 30, yy), fill=TRENCH, width=14)
        d.text((x + 48, yy), text, fill=TXT, font=F(24), anchor="lm")

def district():
    W, H = 2400, 1500; im = Image.new("RGB", (W, H), BG); d = ImageDraw.Draw(im)
    mx = lambda p: (W - p[0], p[1]); my = lambda p: (p[0], H - p[1])
    d.text((W / 2, 50), "DISTRICT  -  4v4  -  two lanes, alley jungle, trench", fill=TXT, font=F(40), anchor="mm")
    # trench (walkable, neutral, links both lanes at the middle)
    poly(d, [(1200, 250), (1200, 1250)], 130, TRENCH)
    # alleys, drawn for half A and mirrored
    half = [[(700, 262), (800, 520), (900, 750), (800, 980), (700, 1238)], [(330, 750), (900, 750), (1200, 750)],
            [(800, 520), (1200, 470)], [(800, 980), (1200, 1030)]]
    for path in half:
        poly(d, path, 46, ALLEY); poly(d, [mx(p) for p in path], 46, ALLEY)
    # lanes
    top = [(300, 650), (500, 310), (900, 250), (1200, 240), (1500, 250), (1900, 310), (2100, 650)]
    poly(d, top, 120, LANE); poly(d, [my(p) for p in top], 120, LANE)
    base(d, 220, 750, 190, A); base(d, 2180, 750, 190, B)
    d.text((1200, 160), "TOP LANE", fill=TXT, font=F(28), anchor="mm"); d.text((1200, 1345), "BOTTOM LANE", fill=TXT, font=F(28), anchor="mm")
    d.text((1265, 640), "TRENCH", fill=TXT, font=F(24), anchor="lm")
    for bx, by in [(700, 350), (1080, 330), (1040, 750), (1200, 540)]:
        for p in {(bx, by), mx((bx, by)), my((bx, by)), mx(my((bx, by)))}: brush(d, *p)
    for (x, y), lab in [((640, 280), "inner"), ((960, 247), "outer")]:
        for p, col in [((x, y), A), (my((x, y)), A), (mx((x, y)), B), (mx(my((x, y))), B)]: node(d, p[0], p[1], col, lab)
    core(d, 220, 750, A, "CORE"); core(d, 2180, 750, B, "CORE")
    for p in [(800, 520), mx((800, 520))]: camp(d, *p, "disc swarm")
    for p in [(800, 980), mx((800, 980))]: camp(d, *p, "scrap hounds")
    for p in [(900, 750), mx((900, 750))]: camp(d, *p, "feral vendor")
    camp(d, 1200, 900, "construction mech", big=True)
    legend(d, 60, 1180, [("core", "Core"), ("node", "Defense Node (2 per lane and team)"), ("camp", "neutral camp (large = contested)"),
                         ("brush", "cover (reed planters)"), ("lane", "lane"), ("alley", "alley"), ("trench", "trench")])
    d.text((W - 60, 1440), "magenta = team A, lime = team B. Mirrored left to right. Proposal, not final.", fill=TXT, font=F(22), anchor="rm")
    im.save(os.path.join(OUT, "district_4v4.png"))

def alley(labels=True):
    W, H = L.W, L.H; im = Image.new("RGB", (W, H), BG); d = ImageDraw.Draw(im)
    mx = lambda p: (W - p[0], p[1]); (BX, BY) = L.BASE
    if labels: d.text((W / 2, 50), "BACKSTREET  -  1v1 / 2v2  -  one lane", fill=TXT, font=F(40), anchor="mm")
    poly(d, L.LANE, L.LANE_WIDTH, LANE)
    for pocket in L.LOOPS:
        poly(d, pocket, L.ALLEY_WIDTH, ALLEY); poly(d, [mx(p) for p in pocket], L.ALLEY_WIDTH, ALLEY)
    base(d, BX, BY, L.BASE_RADIUS, A); base(d, W - BX, BY, L.BASE_RADIUS, B)
    for (x, y), lab in L.NODES:
        node(d, x, y, A, lab if labels else ""); node(d, W - x, y, B, lab if labels else "")
    (HX, HY), HR = L.HOME, L.HOME_RADIUS
    for (x, col) in ((HX, A), (W - HX, B)): d.ellipse((x - HR, HY - HR, x + HR, HY + HR), outline=col, width=4)
    (CX, CY) = L.CORE
    core(d, CX, CY, A, "CORE" if labels else ""); core(d, W - CX, CY, B, "CORE" if labels else "")
    for bx, by in L.BRUSH:
        for p in {(bx, by), mx((bx, by))}: brush(d, *p, w=2 * L.BRUSH_HALF[0], h=2 * L.BRUSH_HALF[1])
    if not labels:
        wide = Image.new("RGB", (2400, 1350), BG); wide.paste(im.crop((0, 100, 2400, 740)), (0, 355)); wide.save(os.path.join(OUT, "backstreet_solo_base.png")); return
    legend(d, 60, 690, [("node", "Defense Node (3 per team, destroyed in order)"), ("brush", "cover"), ("alley", "side loop (a way around, room to dodge)")])
    d.text((W - 60, 780), "magenta = team A, lime = team B. Mirrored left to right. Proposal, not final.", fill=TXT, font=F(22), anchor="rm")
    im.save(os.path.join(OUT, "backstreet_solo.png"))

alley(); alley(labels=False); print("ok")
