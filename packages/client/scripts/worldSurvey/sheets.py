"""Side-by-side sheets of two audit captures (look.ts LOOK_STOPS=audit): one sheet per area, every stop a row with the
first capture left and the second right, labelled with the stop's map position.

  python3 -I sheets.py <left stills dir of a map> <right stills dir of the same map> <out dir> [left label] [right label]
"""
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw

CELL = (960, 540)


def main():
    left, right, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    labels = (sys.argv[4] if len(sys.argv) > 4 else "build", sys.argv[5] if len(sys.argv) > 5 else "now")
    out.mkdir(parents=True, exist_ok=True)
    for route in json.loads((left / "routes.json").read_text()):
        folder = f"{route['name']}-24"
        rows = [(i, pose) for i, pose in enumerate(route["poses"])
                if (left / folder / f"{i:04d}.png").exists() and (right / folder / f"{i:04d}.png").exists()]
        if not rows:
            continue
        sheet = Image.new("RGB", (CELL[0] * 2, CELL[1] * len(rows)), "black")
        draw = ImageDraw.Draw(sheet)
        for row, (i, (x, z)) in enumerate(rows):
            for col, side in enumerate((left, right)):
                still = Image.open(side / folder / f"{i:04d}.png").convert("RGB").resize(CELL, Image.LANCZOS)
                sheet.paste(still, (col * CELL[0], row * CELL[1]))
                draw.rectangle((col * CELL[0], row * CELL[1], col * CELL[0] + 250, row * CELL[1] + 26), fill="black")
                draw.text((col * CELL[0] + 6, row * CELL[1] + 7), f"{labels[col]}  {route['name']} {i}  ({x:.0f}, {z:.0f})", fill="white")
        sheet.save(out / f"{left.name}-{route['name']}.jpg", quality=84)


main()
