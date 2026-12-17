"""The two cameras of the map shot as numbers: where a map point lands in a tile's picture.

Map space is metres, x east, y south, h up (CyberlaneCoords.h). Both cameras are the ones Trials/MapShot.cpp poses:
  top    straight down without perspective, north up, east right; the tile's map rectangle fills the picture
  match  the match camera of ACyberlaneCameraRig (pitch 52 degrees, vertical field of view 35 degrees, the distance
         along the view from the focus on the ground), with its focus anywhere (the game clamps it to the map)
Standard library only: it runs on the build machine's plain python3 too.
"""
import math

PITCH_DEG = 52.0   # CyberlaneCamera::PitchDegrees
FOV_DEG = 35.0     # CyberlaneCamera::FovDegrees, vertical


class Top:
    HEIGHT = 300.0   # the camera's height (Trials/MapShot.cpp, `height`)

    def __init__(self, x0, y0, x1, y1, width, height):
        self.x0, self.y0, self.x1, self.y1, self.w, self.h = x0, y0, x1, y1, width, height

    def pixel(self, x, y, h=0.0):
        """Picture pixel (column, row) and depth (metres below the camera)."""
        return (x - self.x0) / (self.x1 - self.x0) * self.w, (y - self.y0) / (self.y1 - self.y0) * self.h, self.HEIGHT - h

    def box_pixels(self, box):
        """The pixel rectangle a map box covers, clipped to the picture, and the depth of its top; or None."""
        x0, y0, _, x1, y1, h1 = box
        a = self.pixel(x0, y0)
        b = self.pixel(x1, y1)
        return clip(a[0], a[1], b[0], b[1], self.w, self.h), self.HEIGHT - h1

    def footprint(self):
        return [(self.x0, self.y0), (self.x1, self.y0), (self.x1, self.y1), (self.x0, self.y1)]

    def describe(self):
        return {"kind": "top", "projection": "orthographic, straight down, north up, east right",
                "rect": [round(v, 3) for v in (self.x0, self.y0, self.x1, self.y1)],
                "metresPerPixel": round((self.x1 - self.x0) / self.w, 6)}


class Match:
    def __init__(self, fx, fy, distance, width, height):
        self.fx, self.fy, self.d, self.w, self.h = fx, fy, distance, width, height
        p = math.radians(PITCH_DEG)
        self.sp, self.cp = math.sin(p), math.cos(p)
        self.tan = math.tan(math.radians(FOV_DEG) / 2)
        self.aspect = width / height
        # Camera in three.js axes (x east, y up, z south), looking along (0, -sin p, -cos p); right +x; up (0, cos p, -sin p).
        self.c = (fx, self.sp * distance, fy + self.cp * distance)

    def camera(self, x, y, h):
        vx, vy, vz = x - self.c[0], h - self.c[1], y - self.c[2]
        depth = -self.sp * vy - self.cp * vz
        side = vx
        up = self.cp * vy - self.sp * vz
        return side, up, depth

    def pixel(self, x, y, h=0.0):
        side, up, depth = self.camera(x, y, h)
        if depth <= 0.05:
            return None
        nx = side / (depth * self.tan * self.aspect)
        ny = up / (depth * self.tan)
        return (nx + 1) / 2 * self.w, (1 - ny) / 2 * self.h, depth

    def box_pixels(self, box):
        """The pixel rectangle of a map box's eight corners, clipped to the picture, and its nearest depth; or None."""
        x0, y0, h0, x1, y1, h1 = box
        pts = []
        for x in (x0, x1):
            for y in (y0, y1):
                for h in (h0, h1):
                    side, up, depth = self.camera(x, y, h)
                    pts.append((side, up, depth))
        near = min(p[2] for p in pts)
        if max(p[2] for p in pts) <= 0.05:
            return None, None
        # Corners behind the camera: clamp them just in front, which widens the rectangle (good enough for a list).
        cols, rows = [], []
        for side, up, depth in pts:
            depth = max(depth, 0.05)
            cols.append((side / (depth * self.tan * self.aspect) + 1) / 2 * self.w)
            rows.append((1 - up / (depth * self.tan)) / 2 * self.h)
        return clip(min(cols), min(rows), max(cols), max(rows), self.w, self.h), max(near, 0.0)

    def ground(self, nx, ny):
        """The map point under a picture position in normalised coordinates (-1..1, y up), or None above the horizon."""
        dx = nx * self.tan * self.aspect
        dy = -self.sp + ny * self.tan * self.cp
        dz = -self.cp - ny * self.tan * self.sp
        if dy >= -1e-9:
            return None
        t = -self.c[1] / dy
        return self.c[0] + dx * t, self.c[2] + dz * t

    def footprint(self):
        """The ground corners of the picture: top left, top right, bottom right, bottom left."""
        return [self.ground(-1, 1), self.ground(1, 1), self.ground(1, -1), self.ground(-1, -1)]

    def describe(self):
        cx, cy, cz = self.c
        return {"kind": "match", "projection": "perspective, the match camera", "focus": [round(self.fx, 3), round(self.fy, 3)],
                "distance": self.d, "pitchDeg": PITCH_DEG, "verticalFovDeg": FOV_DEG,
                "position": [round(cx, 3), round(cz, 3), round(cy, 3)]}


def clip(a, b, c, d, w, h):
    x0, x1 = max(0.0, min(a, c)), min(float(w), max(a, c))
    y0, y1 = max(0.0, min(b, d)), min(float(h), max(b, d))
    if x1 <= x0 or y1 <= y0:
        return None
    return [int(x0), int(y0), int(math.ceil(x1)), int(math.ceil(y1))]


def cell_name(col, row):
    """Grid cell of a tile as on a map: columns A, B, ... Z, AA, AB ... from the west, rows 01, 02 ... from the north."""
    letters = ""
    n = col
    while True:
        letters = chr(ord("A") + n % 26) + letters
        n = n // 26 - 1
        if n < 0:
            break
    return "%s%02d" % (letters, row + 1)
