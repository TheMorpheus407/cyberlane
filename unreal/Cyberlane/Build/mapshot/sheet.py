#!/usr/bin/env python3
"""Overview pictures of a map shot, made from its small pictures (light: runs on this workstation).

    sheet.py <map shot dir> [width]

<dir>/overview-top.jpg   the stitched top-down map, scaled down, with the grid of its tiles and their cells
<dir>/overview-cam.jpg   every match-camera tile, small, in its place in the focus grid, with its cell
"""
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont


def font(size):
    for name in ("DejaVuSans-Bold.ttf", "DejaVuSans.ttf", "LiberationSans-Bold.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            pass
    try:
        return ImageFont.load_default(size=size)
    except TypeError:
        return ImageFont.load_default()


def label(draw, xy, text, f, fill=(255, 255, 255)):
    x, y = xy
    for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1), (1, 1)):
        draw.text((x + dx, y + dy), text, font=f, fill=(0, 0, 0))
    draw.text((x, y), text, font=f, fill=fill)


def main():
    d = sys.argv[1]
    width = int(sys.argv[2]) if len(sys.argv) > 2 else 2400
    plan = json.load(open(os.path.join(d, "tiles.json")))
    m = plan["map"]
    frame = json.load(open(os.path.join(d, "frame.json"))) if os.path.exists(os.path.join(d, "frame.json")) else {}
    made = open(os.path.join(d, "commit.txt")).read().split()[0][:10] if os.path.exists(os.path.join(d, "commit.txt")) else ""
    s = plan.get("stitched")
    thumb = os.path.join(d, "thumbs", "%s-top-4096.jpg" % m)
    if s and os.path.exists(thumb):
        img = Image.open(thumb).convert("RGB")
        k = width / img.width
        img = img.resize((width, round(img.height * k)), Image.LANCZOS)
        head = 56
        sheet = Image.new("RGB", (img.width, img.height + head), (8, 10, 16))
        sheet.paste(img, (0, head))
        g = ImageDraw.Draw(sheet)
        cw, ch = img.width / s["cols"], img.height / s["rows"]
        f = font(max(10, int(ch * 0.16)))
        for c in range(s["cols"] + 1):
            g.line([(c * cw, head), (c * cw, head + img.height)], fill=(255, 255, 255), width=1)
        for r in range(s["rows"] + 1):
            g.line([(0, head + r * ch), (img.width, head + r * ch)], fill=(255, 255, 255), width=1)
        for t in plan["tiles"]:
            if t["set"] == "top":
                label(g, (t["col"] * cw + 4, head + t["row"] * ch + 2), t["cell"], f, (255, 236, 120))
        x0, y0, x1, y1 = s["rect"]
        label(g, (12, 10), "%s from above: %d x %d tiles (%s-top-<cell>.jpg), %g px/m, stitched %d x %d px; map x %.1f..%.1f m, y %.1f..%.1f m; held at match second %.2f%s"
              % (m, s["cols"], s["rows"], m, s["ppm"], s["size"][0], s["size"][1], x0, x1, y0, y1, frame.get("now", 0), (", built from " + made) if made else ""), font(20))
        sheet.save(os.path.join(d, "overview-top.jpg"), quality=85)
        print("overview-top.jpg %d x %d" % sheet.size)

    cams = [t for t in plan["tiles"] if t["set"] == "cam"]
    if cams:
        cols = max(t["col"] for t in cams) + 1
        rows = max(t["row"] for t in cams) + 1
        tw = max(80, width // cols)
        th = round(tw * plan["picture"][1] / plan["picture"][0])
        head = 56
        sheet = Image.new("RGB", (cols * tw, rows * th + head), (8, 10, 16))
        g = ImageDraw.Draw(sheet)
        f = font(max(10, th // 7))
        for t in cams:
            p = os.path.join(d, "thumbs", t["file"])
            x, y = t["col"] * tw, head + t["row"] * th
            if os.path.exists(p):
                sheet.paste(Image.open(p).convert("RGB").resize((tw - 2, th - 2), Image.LANCZOS), (x + 1, y + 1))
            else:
                g.rectangle([x + 1, y + 1, x + tw - 2, y + th - 2], outline=(200, 60, 60))
            label(g, (x + 4, y + 2), "%s %g/%g" % (t["cell"], t["camera"]["focus"][0], t["camera"]["focus"][1]), f, (255, 236, 120))
        label(g, (12, 10), "%s at the match camera (pitch 52, 35 degrees, %g m): %d x %d tiles (%s-cam-<cell>.jpg, 3840 x 2560), focus every %g m, label = cell and focus x/y"
              % (m, plan.get("camDistance", 24), cols, rows, m, plan.get("camStep", 16)), font(20))
        sheet.save(os.path.join(d, "overview-cam.jpg"), quality=85)
        print("overview-cam.jpg %d x %d" % sheet.size)


if __name__ == "__main__":
    main()
