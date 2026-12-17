"""Index the native survey grid by position and assemble rows for locating individual full-size stills."""
import csv
import json
import sys
from pathlib import Path
from PIL import Image, ImageDraw


def sheets(source, dest):
    routes = json.loads((source / "routes.json").read_text())
    dest.mkdir(parents=True, exist_ok=True)
    with (dest / "grid.csv").open("w", newline="") as out:
        writer = csv.writer(out, lineterminator="\n")
        writer.writerow(("map", "zoom", "x", "z", "file"))
        for zoom in (19, 33):
            for j, route in enumerate(routes):
                if j % 3 == 0:
                    sheet = Image.new("RGB", (6*242, 9*158), "#091421")
                    ink = ImageDraw.Draw(sheet)
                folder = source / (route["name"] + "-" + str(zoom))
                if int((folder / "finished").read_text()) != len(route["poses"]):
                    raise ValueError(f"Incomplete survey at {folder}")
                for i, (x,z) in enumerate(route["poses"]):
                    photo = folder / f"{i:04}.jpg"
                    with Image.open(photo) as image:
                        if image.size != (1920,1080):
                            raise ValueError(f"Unexpected viewport at {photo}")
                        image.draft("RGB", (480,270))
                        image.thumbnail((240,135),Image.Resampling.LANCZOS)
                        px,py = (i%6)*242, ((j%3)*3+i//6)*158
                        sheet.paste(image,(px,py))
                    ink.text((px+4,py+135),f"{source.name} {zoom} m    {x:.1f}, {z:.1f}",fill="#e7ebed")
                    writer.writerow((source.name,zoom,round(x,2),round(z,2),photo.relative_to(source)))
                if j%3 == 2 or j+1 == len(routes):
                    sheet.save(dest / f"{source.name}-{zoom}-{j//3:02}.jpg",quality=88)


if __name__ == "__main__":
    sheets(Path(sys.argv[1]),Path(sys.argv[2]))
