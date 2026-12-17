#!/usr/bin/env python3
"""A contact sheet of a film (Build/checks/film.sh): the stills side by side over time, cut around the filmed body.

    sheet.py <film dir> <name> <out.jpg> [--every n] [--from i] [--count n] [--columns n] [--cell w h]
             [--zoom f] [--whole] [--note "text"] [--mark <seconds>,<seconds>...]
             [--around <seconds>,<seconds>... [--lead <seconds>]]

Each cell is cut from its still around the body (the film's log says where its feet and head are in the picture)
and carries the match time; a cell at or just after a time given with --mark (a release) gets a bright frame.
--zoom widens (below 1) or narrows the cut; --whole takes the whole still instead. --around makes one row per
moment (a release), starting --lead seconds (0.27) before it.
"""
import os
import re
import sys

from PIL import Image, ImageDraw, ImageFont

args = sys.argv[1:]


def opt(name, default, count=1, cast=float):
    if name not in args:
        return default
    i = args.index(name)
    values = [cast(v) for v in args[i + 1:i + 1 + count]]
    return values[0] if count == 1 else values


folder, name, out = args[0], args[1], args[2]
every = int(opt("--every", 1))
first = int(opt("--from", 0))
count = int(opt("--count", 1000))
columns = int(opt("--columns", 8))
cell_w, cell_h = [int(v) for v in opt("--cell", [300, 400], 2)]
zoom = opt("--zoom", 1.0)
whole = "--whole" in args
note = opt("--note", "", cast=str)
marks = [float(v) for v in opt("--mark", "", cast=str).split(",") if v]
around = [float(v) for v in opt("--around", "", cast=str).split(",") if v]
lead = opt("--lead", 0.27)

frames = []
for line in open(os.path.join(folder, name + ".log")):
    m = re.search(r"film (\d+) t=([\d.]+) frame=\d+ feet=(-?\d+),(-?\d+) head=(-?\d+),(-?\d+)", line)
    if m:
        frames.append((int(m.group(1)), float(m.group(2)), int(m.group(3)), int(m.group(4)), int(m.group(5)), int(m.group(6))))
step = frames[1][1] - frames[0][1] if len(frames) > 1 else 1 / 30
picked = frames[first::every][:count]
if around:
    # One row per moment: it starts `lead` seconds before the moment and marks it.
    picked = []
    for moment in around:
        start = min(range(len(frames)), key=lambda i: abs(frames[i][1] - (moment - lead)))
        row = frames[start::every][:columns]
        picked += row + [None] * (columns - len(row))
    marks = marks + around
rows = (len(picked) + columns - 1) // columns
head = 26 if note else 0
sheet = Image.new("RGB", (columns * cell_w, rows * cell_h + head), (12, 12, 16))
draw = ImageDraw.Draw(sheet)
try:
    font = ImageFont.truetype("DejaVuSans.ttf", 15)
except OSError:
    font = ImageFont.load_default()
if note:
    draw.text((6, 4), note, fill=(235, 235, 235), font=font)
for k, cell in enumerate(picked):
    if cell is None:
        continue
    index, t, fx, fy, hx, hy = cell
    image = Image.open(os.path.join(folder, "%s-%03d.jpg" % (name, index)))
    if whole:
        cut = image
    else:
        # Two metres of body between feet and head: the cut is 2.2 times that high, the body in its lower middle.
        tall = max(40.0, ((fx - hx) ** 2 + (fy - hy) ** 2) ** 0.5) * 2.2 / zoom
        tall = min(tall, image.height, image.width * cell_h / cell_w)
        wide = tall * cell_w / cell_h
        # The cut stays inside the still.
        cx = min(max((fx + hx) / 2, wide / 2), image.width - wide / 2)
        cy = min(max((fy + hy) / 2 - tall * 0.04, tall / 2), image.height - tall / 2)
        cut = image.crop((int(cx - wide / 2), int(cy - tall / 2), int(cx + wide / 2), int(cy + tall / 2)))
    cut = cut.resize((cell_w, cell_h), Image.LANCZOS)
    x, y = (k % columns) * cell_w, (k // columns) * cell_h + head
    sheet.paste(cut, (x, y))
    marked = any(t - step * every + 1e-4 < mark <= t + 1e-4 for mark in marks)
    draw.rectangle((x, y, x + cell_w - 1, y + cell_h - 1), outline=(255, 230, 60) if marked else (40, 40, 48), width=4 if marked else 1)
    draw.rectangle((x + 4, y + 4, x + 86, y + 24), fill=(0, 0, 0))
    draw.text((x + 8, y + 5), "%.3f s" % t, fill=(255, 230, 60) if marked else (230, 230, 230), font=font)
os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
sheet.save(out, quality=88)
print(out, sheet.size, len(picked), "cells")
