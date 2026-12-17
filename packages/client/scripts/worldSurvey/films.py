"""Encode matching native surveys and a two-up chaptered review.

python packages/client/scripts/worldSurvey/films.py <survey root> <output folder>
Each build/map folder contains the output of recordSurvey. A legacy
<root>/<map>.json pose file is also accepted for the original capture.
"""

import argparse
import json
import subprocess
from pathlib import Path

FPS = 18


def routes_for(root, build, map_id):
    path = root / build / map_id / "routes.json"
    routes = json.loads((path if path.exists() else root / f"{map_id}.json").read_text())
    return {route["name"]: route["poses"] for route in routes} if isinstance(routes, list) else routes


def chapters_for(root, build, map_id, zoom, routes):
    chapters, files = [], []
    for label, poses in routes.items():
        folder = root / build / map_id / f"{label}-{zoom}"
        paths = sorted(folder.glob("*.jpg"))
        expected = [f"{i:04}.jpg" for i in range(len(poses))]
        if [p.name for p in paths] != expected or int((folder / "finished").read_text()) != len(poses):
            raise ValueError(f"Incomplete sequence at {folder}")
        chapters.append(dict(route=label, firstFrame=len(files), count=len(poses), start=len(files) / FPS))
        files.extend(paths)
    return chapters, files


def properties(path):
    cmd = ["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
           "stream=width,height,nb_frames,r_frame_rate", "-of", "json", str(path)]
    stream = json.loads(subprocess.check_output(cmd))["streams"][0]
    return stream["width"], stream["height"], int(stream["nb_frames"]), stream["r_frame_rate"]


def native_movie(out, paths):
    args = ["ffmpeg", "-loglevel", "error", "-y", "-threads", "2", "-f", "image2pipe",
            "-framerate", str(FPS), "-vcodec", "mjpeg", "-i", "pipe:0", "-c:v", "libx264",
            "-threads", "2", "-crf", "24", "-preset", "veryfast", "-pix_fmt", "yuv420p",
            "-movflags", "+faststart", str(out)]
    with subprocess.Popen(args, stdin=subprocess.PIPE) as job:
        for path in paths:
            job.stdin.write(path.read_bytes())
        job.stdin.close()
        if job.wait():
            raise RuntimeError(f"Encoder failed for {out}")


def compare(root, output, map_id, zoom, reuse):
    key = f"{map_id}-{zoom}"
    native = []
    previous = {}
    for build in ("start", "final"):
        routes = routes_for(root, build, map_id)
        if build == "final" and list(routes.items()) != list(previous.items()):
            raise ValueError(f"Camera paths differ in {map_id}")
        previous = routes
        chapters, paths = chapters_for(root, build, map_id, zoom, routes)
        directory = root / "proof" / build
        directory.mkdir(parents=True, exist_ok=True)
        movie = directory / f"{key}.mp4"
        (directory / f"{key}.json").write_text(json.dumps(chapters, indent=1) + "\n")
        expected = (1600, 900, len(paths), f"{FPS}/1")
        if build not in reuse or not movie.exists():
            native_movie(movie, paths)
        if properties(movie) != expected:
            raise ValueError(f"Unexpected native dimensions, rate or frame count at {movie}")
        native.append(movie)
    # One insertion per JPEG preserves short links and gives the comparison the native chapter times.
    metadata = [";FFMETADATA1", f"title={map_id} at {zoom} m — start (left) / final (right)"]
    for chapter in chapters:
        first = chapter["firstFrame"]
        metadata.extend(("[CHAPTER]", f"TIMEBASE=1/{FPS}", f"START={first}",
                         f"END={first + chapter['count']}", "title=" + chapter["route"]))
    meta = root / "proof" / "final" / f"{key}.ffmetadata"
    meta.write_text("\n".join(metadata) + "\n")
    dest = output / f"{key}.mp4"
    subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", "-y", "-filter_complex_threads", "1",
                    "-threads", "2", "-i", str(native[0]), "-threads", "2", "-i", str(native[1]),
                    "-i", str(meta), "-filter_complex",
                    "[0:v]scale=480:270:flags=lanczos[a];[1:v]scale=480:270:flags=lanczos[b];[a][b]hstack[v]",
                    "-map", "[v]", "-map_chapters", "2", "-map_metadata", "2", "-c:v", "libx264",
                    "-threads", "2", "-crf", "27", "-preset", "fast", "-pix_fmt", "yuv420p",
                    "-movflags", "+faststart", str(dest)], check=True)
    if properties(dest) != (960, 270, len(paths), f"{FPS}/1"):
        raise ValueError(f"Unexpected comparison dimensions, rate or frame count at {dest}")
    print(f"{dest}  {len(chapters)} chapters, {len(paths)} frames", flush=True)


if __name__ == "__main__":
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("root", type=Path)
    args.add_argument("output", type=Path)
    args.add_argument("--map", choices=("district", "backstreet"), action="append")
    args.add_argument("--zoom", choices=(19, 33), type=int, action="append")
    args.add_argument("--reuse", choices=("start", "final"), action="append", default=[],
                      help="Reuse an already encoded native movie from this capture without overwriting it.")
    options = args.parse_args()
    options.output.mkdir(parents=True, exist_ok=True)
    for map_id in options.map or ("district", "backstreet"):
        for zoom in options.zoom or (19, 33):
            compare(options.root, options.output, map_id, zoom, options.reuse)
