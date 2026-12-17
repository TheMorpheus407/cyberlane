"""Find pan frames worth inspecting at native resolution after accounting for camera translation.

python packages/client/scripts/worldSurvey/motion.py <map capture directory> <routes.json> <result.json>
"""
import json
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image

WIDTH, HEIGHT = 320, 180
ASPECT = 16 / 9
TAN = math.tan(math.radians(35 / 2))
SINE = math.sin(math.radians(52))
COSINE = math.cos(math.radians(52))
V, U = np.mgrid[:HEIGHT, :WIDTH]
SIDE = ((U + .5) / WIDTH * 2 - 1) * ASPECT * TAN
UP = (1 - (V + .5) / HEIGHT * 2) * TAN


def residual(current, previous, dx, dz, zoom):
    # Multiple planes keep the differential parallax of a tall roof from ranking as a streaming discontinuity.
    minimum = np.full((HEIGHT, WIDTH), np.inf)
    for height in (0., .8, 2., 3.5, 5.5):
        depth = (height - zoom * SINE) / (-SINE + UP * COSINE)
        prev_depth = np.maximum(1, depth - COSINE * dz)
        u = (.5 + (SIDE * depth + dx) / (2 * ASPECT * TAN * prev_depth)) * WIDTH - .5
        v = (.5 - (UP * depth - SINE * dz) / (2 * TAN * prev_depth)) * HEIGHT - .5
        valid = (u >= 0) & (u < WIDTH - 1) & (v >= 0) & (v < HEIGHT - 1)
        x = np.clip(u.astype(int), 0, WIDTH - 2)
        y = np.clip(v.astype(int), 0, HEIGHT - 2)
        fx = (u - x)[..., None]
        fy = (v - y)[..., None]
        prediction = ((1 - fx) * previous[y, x] + fx * previous[y, x+1]) * (1 - fy)
        prediction += ((1 - fx) * previous[y+1, x] + fx * previous[y+1, x+1]) * fy
        err = np.mean(np.abs(prediction - current), axis=2)
        minimum = np.minimum(minimum, np.where(valid, err, np.inf))
    shared = minimum[np.isfinite(minimum)]
    return round(float(np.mean(shared > 28)) * 100, 3)


def audit(directory, routes, output):
    if isinstance(routes, list):
        routes = {r['name']: r['poses'] for r in routes}
    summary = {}
    for name, poses in routes.items():
        for zoom in (19, 33):
            folder = directory / f'{name}-{zoom}'
            frames = sorted(folder.glob('*.jpg'))
            if len(frames) != len(poses):
                raise ValueError(f'{folder} has {len(frames)} frames for {len(poses)} poses')
            scores = []
            previous = None
            for i, file in enumerate(frames):
                with Image.open(file) as image:
                    if image.size != (1600, 900):
                        raise ValueError(str(file))
                    image.draft('RGB', (400, 225))
                    current = np.asarray(image.resize((WIDTH, HEIGHT), Image.Resampling.BILINEAR), dtype=np.float32)
                if previous is not None:
                    dx, dz = np.subtract(poses[i], poses[i-1])
                    scores.append((residual(current, previous, dx, dz, zoom), i))
                previous = current
            scores.sort(reverse=True)
            summary[folder.name] = {'frames':len(frames), 'largestChangePercent':scores[0][0], 'frame':scores[0][1],
                                    'medianChangePercent':scores[len(scores)//2][0]}
    output.write_text(json.dumps(summary, indent=2) + '\n')


if __name__ == '__main__':
    audit(Path(sys.argv[1]), json.loads(Path(sys.argv[2]).read_text()), Path(sys.argv[3]))
