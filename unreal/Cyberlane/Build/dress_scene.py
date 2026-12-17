"""The wear and clutter of the city, placed by rule on a dumped map (used by stage_scene.py).

    dress(scene, decal_cells, bounds, focus, radius, options) -> adds scene["decals"], adds and removes meshes

Options (a staging file's "dress"): reach (metres around the focus), map, and the layers a quality level may
drop: southRow, clutter, walls, roofs, litter (all true by default; Settings.md, section 5a).

Nothing here touches the playable area or what blocks it: decals are pictures on what stands there, props stand
on the deck (never on a walkable cell), and the row of buildings below the bottom lane stands in the opening
south of it, outside the map's walkable grid.

Rules (all seeded from positions, so a place looks the same in every still):
- Road: stains, cracks and patches spread thin over the asphalt; litter gathers in the gutters and thins out
  towards the lane's middle, where a fight has to read.
- Low walls along the kerbs: stickers, small tags, water runs.
- Quay walls (the faces below the deck): large pieces of graffiti, rows of paste-ups, long leaks.
- Buildings: leaks down from the roof line on every face the camera can see, grime low on the walls, graffiti and
  posters on side and rear walls (never across a shop front), stains and litter on the roofs.
- Clutter (rubbish piles, dumpsters, crate stacks, barrels) against the walls behind the kerb, where nothing stands.
- The row below the bottom lane: the shop fronts that were pasted flat onto the quay wall are taken out; service
  buildings stand there with their rear to the camera, their roofs just below the deck, carrying roof kit.
"""
import math
import random

UP = [0.0, 1.0, 0.0]


def _cells(decal_cells, kind, skip=()):
    return [c for c in decal_cells.get(kind, {}).get("cells", []) if c["name"] not in skip]


class Dresser:
    def __init__(self, scene, decal_cells, bounds, focus, radius, options):
        self.scene, self.cells, self.bounds, self.focus, self.radius, self.options = scene, decal_cells, bounds, focus, radius, options
        self.decals = []
        grid = scene["map"]
        self.cell, self.cols, self.rows = grid["cell"], grid["cols"], grid["rows"]
        walk = bytearray()
        value = 0
        for run in grid["walk"]:
            walk += bytes([value]) * run
            value ^= 1
        self.walk = walk
        self.kerb = self._kerb_distance()

    # ---- the map -------------------------------------------------------------------------------------------------
    def walkable(self, x, y):
        c, r = int(x / self.cell), int(y / self.cell)
        return 0 <= c < self.cols and 0 <= r < self.rows and self.walk[r * self.cols + c] == 1

    def _kerb_distance(self):
        """Per walkable cell, the distance to the nearest cell that is not walkable, in cells (capped at 12)."""
        cols, rows, walk = self.cols, self.rows, self.walk
        dist = [0 if not w else 99 for w in walk]
        for step in range(1, 13):
            changed = False
            for r in range(rows):
                base = r * cols
                for c in range(cols):
                    if dist[base + c] != 99:
                        continue
                    near = False
                    for dr, dc in ((0, 1), (0, -1), (1, 0), (-1, 0)):
                        rr, cc = r + dr, c + dc
                        if not (0 <= rr < rows and 0 <= cc < cols) or dist[rr * cols + cc] == step - 1:
                            near = True
                            break
                    if near:
                        dist[base + c] = step
                        changed = True
            if not changed:
                break
        return dist

    def kerb_metres(self, x, y):
        c, r = int(x / self.cell), int(y / self.cell)
        if not (0 <= c < self.cols and 0 <= r < self.rows):
            return 0.0
        return min(self.kerb[r * self.cols + c], 12) * self.cell

    def near(self, x, y, reach=None):
        return math.hypot(x - self.focus[0], y - self.focus[1]) <= (reach or self.radius)

    # ---- decals --------------------------------------------------------------------------------------------------
    def decal(self, cell, p, d, u, scale=1.0, depth=0.5, opacity=1.0, order=0, width=None):
        w, h = cell["metres"]
        if width:
            h, w = h * width / w, width
        entry = {"m": "MI_" + cell["name"], "p": [round(v, 3) for v in p], "d": d, "u": [round(v, 3) for v in u], "s": [round(w * scale, 3), round(h * scale, 3), depth]}
        if opacity < 0.999:
            entry["o"] = round(opacity, 2)
        if order:
            entry["order"] = order
        self.decals.append(entry)

    def ground_decal(self, cell, x, y, rng, height=0.0, **k):
        a = rng.uniform(0, 2 * math.pi)
        self.decal(cell, [x, height, y], [0, -1, 0], [math.sin(a), 0.0, math.cos(a)], depth=0.3, **k)

    def road(self):
        """Stains and damage over the asphalt, litter in the gutters."""
        # Not on the road: the cyan paint spill (reads as an effect), the white splash with boot prints, and the pale
        # ring of dried salt (ground_stains_07): the one light stain among dark ones, it was seen again in every
        # street picture, and nothing dries to a crust on a road in this rain. Kept to the gutters: the two rusty
        # brown spills, which are loud in the middle of a lane.
        stains = _cells(self.cells, "ground_stains", skip=("ground_stains_07", "ground_stains_13", "ground_stains_14"))
        loud = ("ground_stains_08", "ground_stains_11")
        damage, litter = _cells(self.cells, "ground_damage"), _cells(self.cells, "litter")
        step = 3.0
        x0, x1 = self.focus[0] - self.radius, self.focus[0] + self.radius
        y0, y1 = self.focus[1] - self.radius, self.focus[1] + self.radius
        gx = int(x0 / step)
        while gx * step < x1:
            gy = int(y0 / step)
            while gy * step < y1:
                rng = random.Random(gx * 7919 + gy * 104729 + 17)
                x, y = (gx + rng.random()) * step, (gy + rng.random()) * step
                gy += 1
                if not self.walkable(x, y) or not self.near(x, y):
                    continue
                kd = self.kerb_metres(x, y)
                roll = rng.random()
                if stains and roll < 0.20 and kd > 0.8:
                    cell = rng.choice(stains)
                    if (cell["name"] in loud and kd > 2.0) or (cell["name"] == "ground_stains_00" and rng.random() < 0.9):
                        cell = rng.choice([c for c in stains if c["name"] not in loud and c["name"] != "ground_stains_00"])
                    oil = cell["name"] == "ground_stains_00"       # the rainbow of an oil film: rare, small and thin
                    quiet = 0.6 if cell["name"] in loud or oil else 1.0
                    self.ground_decal(cell, x, y, rng, scale=rng.uniform(0.7, 1.2) * (0.45 if oil else 1.0), opacity=rng.uniform(0.45, 0.75) * quiet)
                elif damage and roll < 0.36 and kd > 0.6:
                    self.ground_decal(rng.choice(damage), x, y, rng, scale=rng.uniform(0.8, 1.4), opacity=rng.uniform(0.6, 0.95))
                # Litter: every cell near a kerb, one cell in nine out on the road.
                for _ in range(3):
                    lx, ly = (gx + rng.random()) * step, (gy - 1 + rng.random()) * step
                    lk = self.kerb_metres(lx, ly) if self.walkable(lx, ly) else 0.0
                    if litter and self.options.get("litter", True) and ((0.2 < lk <= 1.2 and rng.random() < 0.45) or (lk > 1.2 and rng.random() < 0.035)):
                        self.ground_decal(rng.choice(litter), lx, ly, rng, scale=rng.uniform(0.9, 1.5), order=2)
            gx += 1

    def box(self, mesh):
        """A placed model as an oriented box: origin, axes (across, up, front) with their scale, and its extents."""
        b = self.bounds.get(mesh["asset"])
        if not b:
            return None
        m = mesh["matrix"]
        return {"o": [m[12], m[13], m[14]], "x": m[0:3], "y": m[4:7], "z": m[8:11],
                "x0": b["min"][0], "x1": b["max"][0], "z0": b["min"][1], "z1": b["max"][1], "y0": b["min"][2], "y1": b["max"][2]}

    @staticmethod
    def at(box, x, y, z):
        return [box["o"][i] + box["x"][i] * x + box["y"][i] * y + box["z"][i] * z for i in range(3)]

    @staticmethod
    def unit(v):
        n = math.sqrt(sum(c * c for c in v)) or 1.0
        return [c / n for c in v]

    def faces(self, box):
        """The four walls of a box: (name, centre of its foot, outward normal, the wall's length in metres, its direction)."""
        sx = math.sqrt(sum(c * c for c in box["x"]))
        sz = math.sqrt(sum(c * c for c in box["z"]))
        ax, az = self.unit(box["x"]), self.unit(box["z"])
        cx, cz = (box["x0"] + box["x1"]) / 2, (box["z0"] + box["z1"]) / 2
        return [
            ("front", self.at(box, cx, box["y0"], box["z1"]), az, (box["x1"] - box["x0"]) * sx, ax),
            ("back", self.at(box, cx, box["y0"], box["z0"]), [-c for c in az], (box["x1"] - box["x0"]) * sx, ax),
            ("right", self.at(box, box["x1"], box["y0"], cz), ax, (box["z1"] - box["z0"]) * sz, az),
            ("left", self.at(box, box["x0"], box["y0"], cz), [-c for c in ax], (box["z1"] - box["z0"]) * sz, az),
        ]

    def wall_decal(self, cell, foot, normal, along, offset, height, **k):
        p = [foot[0] + along[0] * offset + normal[0] * 0.05, foot[1] + height, foot[2] + along[2] * offset + normal[2] * 0.05]
        self.decal(cell, p, [-normal[0], 0.0, -normal[2]], UP, **k)

    def walls(self):
        leaks, grime = _cells(self.cells, "wall_leaks"), _cells(self.cells, "wall_grime")
        graffiti, posters, stickers = _cells(self.cells, "graffiti"), _cells(self.cells, "posters"), _cells(self.cells, "stickers")
        roof_stains = _cells(self.cells, "ground_stains", skip=("ground_stains_07",)) + grime   # no dried ring in the rain
        litter = _cells(self.cells, "litter")
        for mesh in list(self.scene["meshes"]):
            asset = mesh["asset"]
            m = mesh["matrix"]
            if not self.near(m[12], m[14]):
                continue
            box = self.box(mesh)
            if not box:
                continue
            rng = random.Random(int(m[12] * 100) * 31 + int(m[14] * 100) * 17 + len(asset))
            height = (box["y1"] - box["y0"]) * math.sqrt(sum(c * c for c in box["y"]))
            low_wall = asset.startswith(("streetkit_wall_4m", "streetkit_wall_2m", "streetkit_service_fence", "streetkit_trench_edge"))
            quay = asset.startswith("edges_quay")
            building = asset.startswith(("buildings_", "streetkit_hero_")) and height > 1.8
            if not (low_wall or quay or building):
                continue
            for name, foot, normal, length, along in self.faces(box):
                if normal[2] < -0.25 or length < 0.8:      # a face that looks north is never seen: the camera looks north
                    continue
                if low_wall:
                    if name != "front":
                        continue
                    roll = rng.random()
                    if stickers and roll < 0.30:
                        self.wall_decal(rng.choice(stickers), foot, normal, along, rng.uniform(-0.35, 0.35) * length, rng.uniform(0.35, 0.75), scale=rng.uniform(1.0, 1.6), depth=0.4)
                    elif graffiti and roll < 0.48:
                        self.wall_decal(rng.choice(graffiti), foot, normal, along, rng.uniform(-0.25, 0.25) * length, 0.5, width=rng.uniform(0.7, 1.3), depth=0.4, opacity=0.85)
                    elif leaks and roll < 0.75:
                        cell = rng.choice(leaks)
                        self.wall_decal(cell, foot, normal, along, rng.uniform(-0.4, 0.4) * length, height - 0.5 * 0.95, scale=0.95 / cell["metres"][1], depth=0.4, opacity=0.8)
                    continue
                if quay:
                    if name != "front":
                        continue
                    roll = rng.random()
                    if graffiti and roll < 0.42:
                        size = rng.uniform(2.2, 3.8)
                        cell = rng.choice(graffiti)
                        self.wall_decal(cell, foot, normal, along, rng.uniform(-0.2, 0.2) * length, rng.uniform(1.6, 3.4), width=size, depth=0.8, opacity=0.9)
                    elif posters and roll < 0.62:
                        start = rng.uniform(-0.4, 0.0) * length
                        for k in range(rng.randint(2, 4)):
                            cell = rng.choice(posters)
                            self.wall_decal(cell, foot, normal, along, start + k * 0.95, 1.5 + rng.uniform(-0.1, 0.1), width=0.85, depth=0.8)
                    if leaks and rng.random() < 0.7:
                        cell = rng.choice(leaks)
                        tall = rng.uniform(2.0, 4.0)
                        self.wall_decal(cell, foot, normal, along, rng.uniform(-0.45, 0.45) * length, height - tall / 2, scale=tall / cell["metres"][1], depth=0.8, opacity=0.85, order=-1)
                    continue
                # A building. Leaks from the roof line on every face; grime low; pictures on side and rear walls only.
                front = name == "front"
                count = max(1, int(length / (4.0 if front else 2.2)))
                for k in range(count):
                    if leaks and rng.random() < (0.45 if front else 0.8):
                        cell = rng.choice(leaks)
                        tall = min(height * rng.uniform(0.3, 0.6), 4.5) if not front else min(height * 0.3, 1.6)
                        self.wall_decal(cell, foot, normal, along, (rng.random() - 0.5) * length * 0.9, height - tall / 2 - 0.05, scale=tall / cell["metres"][1], depth=0.7, opacity=0.8, order=-1)
                    if grime and not front and rng.random() < 0.55:
                        cell = rng.choice(grime)
                        self.wall_decal(cell, foot, normal, along, (rng.random() - 0.5) * length * 0.8, rng.uniform(0.6, 1.4), scale=rng.uniform(0.9, 1.5), depth=0.7, opacity=0.8, order=-1)
                if not front and length > 2.0:
                    roll = rng.random()
                    if graffiti and roll < 0.5:
                        self.wall_decal(rng.choice(graffiti), foot, normal, along, rng.uniform(-0.25, 0.25) * length, min(1.4, height * 0.4), width=min(length * 0.6, rng.uniform(1.4, 2.6)), depth=0.7, opacity=0.9)
                    elif posters and roll < 0.8:
                        start = rng.uniform(-0.35, 0.0) * length
                        for k in range(rng.randint(1, 3)):
                            self.wall_decal(rng.choice(posters), foot, normal, along, start + k * 0.8, 1.35, width=0.7, depth=0.7)
            if building and self.options.get("roofs", True):
                # The roof: stains where water stands, litter the wind brought.
                sx = (box["x1"] - box["x0"]) * math.sqrt(sum(c * c for c in box["x"]))
                sz = (box["z1"] - box["z0"]) * math.sqrt(sum(c * c for c in box["z"]))
                top = self.at(box, (box["x0"] + box["x1"]) / 2, box["y1"], (box["z0"] + box["z1"]) / 2)
                for k in range(max(1, int(sx * sz / 14.0))):
                    ox, oz = (rng.random() - 0.5) * sx * 0.7, (rng.random() - 0.5) * sz * 0.7
                    ax, az = self.unit(box["x"]), self.unit(box["z"])
                    px, pz = top[0] + ax[0] * ox + az[0] * oz, top[2] + ax[2] * ox + az[2] * oz
                    cell = rng.choice(roof_stains if rng.random() < 0.7 or not litter else litter)
                    a = rng.uniform(0, 2 * math.pi)
                    self.decal(cell, [px, top[1], pz], [0, -1, 0], [math.sin(a), 0.0, math.cos(a)], scale=rng.uniform(1.0, 1.8), depth=min(1.6, height * 0.25), opacity=0.8)

    # ---- props and buildings -------------------------------------------------------------------------------------
    def place(self, asset, x, y, facing, lift, width=None, scale=None):
        """One model standing at a map point: uniform scale from the wanted width (or the given scale), front towards `facing`."""
        b = self.bounds[asset]
        k = scale if scale else width / (b["max"][0] - b["min"][0])
        yaw = math.radians(facing)
        c, s = math.cos(yaw), math.sin(yaw)
        mesh = {"asset": asset, "matrix": [c * k, 0, -s * k, 0, 0, k, 0, 0, s * k, 0, c * k, 0, x, lift - b["min"][2] * k, y, 1]}
        self.scene["meshes"].append(mesh)
        return mesh

    def free(self, x, y, reach):
        """Nothing placed stands within `reach` metres of the point (boxes of the placed models, on the map's plane)."""
        for mesh in self.scene["meshes"]:
            m = mesh["matrix"]
            if abs(m[12] - x) > 14 or abs(m[14] - y) > 14 or mesh["asset"].startswith(("ground_", "streetkit_curb", "edges_", "kit_camp_pad", "planting_")):
                continue
            b = self.bounds.get(mesh["asset"])
            if not b:
                continue
            sx, sz = math.hypot(m[0], m[2]) or 1e-6, math.hypot(m[8], m[10]) or 1e-6
            dx, dy = x - m[12], y - m[14]
            lx, lz = (dx * m[0] + dy * m[2]) / (sx * sx), (dx * m[8] + dy * m[10]) / (sz * sz)
            if b["min"][0] - reach / sx < lx < b["max"][0] + reach / sx and b["min"][1] - reach / sz < lz < b["max"][1] + reach / sz:
                return False
        return True

    def clutter(self):
        """Rubbish, dumpsters, crates and barrels behind the kerb, on the deck, where nothing stands."""
        kinds = [(k, w) for k, w in (("clutter_rubbish_pile_a", 1.5), ("clutter_dumpster_a", 1.9), ("clutter_crate_stack_a", 1.4), ("clutter_barrels_a", 1.3)) if k in self.bounds]
        if not kinds:
            return 0
        placed = 0
        step = 3.0
        gx = int((self.focus[0] - self.radius) / step)
        while gx * step < self.focus[0] + self.radius:
            gy = int((self.focus[1] - self.radius) / step)
            while gy * step < self.focus[1] + self.radius:
                rng = random.Random(gx * 5003 + gy * 9001 + 5)
                x, y = (gx + rng.random()) * step, (gy + rng.random()) * step
                gy += 1
                if not self.near(x, y) or self.walkable(x, y):
                    continue
                # On the deck near the street: walkable ground within 6 m, none within 1.1 m, and room to stand.
                if any(self.walkable(x + dx, y + dy) for dx in (-1.1, 0, 1.1) for dy in (-1.1, 0, 1.1)):
                    continue
                if not any(self.walkable(x + dx, y + dy) for r in (2.0, 3.5, 5.0, 6.0) for dx, dy in ((0, r), (0, -r), (r, 0), (-r, 0))):
                    continue
                if not (1 < x < self.cols * self.cell - 1 and 1 < y < self.rows * self.cell - 1) or not self.free(x, y, 0.75):
                    continue
                asset, width = rng.choice(kinds)
                self.place(asset, x, y, rng.uniform(0, 360), self.options.get("deck", 0.9), width=width * rng.uniform(0.9, 1.1))
                placed += 1
            gx += 1
        return placed

    def south_row(self):
        """The row below the bottom lane: flat fronts out, service buildings in, rear to the camera, roofs with kit."""
        fronts = [m for m in self.scene["meshes"] if m["asset"].startswith("streetkit_hero_") and m["matrix"][13] < -1.0 and m["matrix"][10] > 0.05]
        if not fronts:
            return 0
        self.scene["meshes"] = [m for m in self.scene["meshes"] if not any(m is f for f in fronts)]
        signs = [m for m in self.scene["meshes"] if m["asset"].startswith("streetkit_sign_") and m["matrix"][13] < 0.0 and any(abs(m["matrix"][14] - f["matrix"][14]) < 1.5 for f in fronts)]
        self.scene["meshes"] = [m for m in self.scene["meshes"] if not any(m is s for s in signs)]
        xs = [f["matrix"][12] for f in fronts]
        line = {}
        for f in fronts:
            line[f["matrix"][12]] = f["matrix"][14]
        base = min(f["matrix"][13] for f in fronts)

        def quay_y(x):
            nearest = min(line, key=lambda k: abs(k - x))
            return line[nearest]

        stock = [k for k in ("buildings_service_row_ultra", "buildings_substation_ultra", "buildings_market_hall_ultra", "buildings_kestrel_garage_ultra",
                             "buildings_holdfast_ultra", "buildings_spotless_ultra", "buildings_transit_booth_ultra", "buildings_charge_ultra") if k in self.bounds]
        kit = [k for k in ("streetkit_roof_ac_ultra", "streetkit_roof_tank_ultra", "streetkit_roof_vent_ultra") if k in self.bounds]
        rng = random.Random(4711)
        x, end, count = min(xs) - 6.0, max(xs) + 6.0, 0
        vents = self.scene.setdefault("vents", [])
        while x < end:
            asset = rng.choice(stock)
            b = self.bounds[asset]
            roof = rng.uniform(-0.6, 0.15)                       # roofs just below the lane's floor
            k = (roof - base) / (b["max"][2] - b["min"][2])
            width, depth = k * (b["max"][0] - b["min"][0]), k * (b["max"][1] - b["min"][1])
            cx = x + width / 2
            cy = quay_y(cx) + 0.55 + depth / 2
            self.place(asset, cx, cy, 180.0, base, scale=k)     # its front to the quay wall, its rear to the camera
            for n in range(rng.randint(2, 4)):
                part = rng.choice(kit)
                px, py = cx + (rng.random() - 0.5) * width * 0.7, cy + (rng.random() - 0.5) * depth * 0.6
                self.place(part, px, py, rng.choice((0, 90, 180, 270)), roof, scale=rng.uniform(0.95, 1.25))
                if part.startswith("streetkit_roof_vent") or rng.random() < 0.3:
                    vents.append({"pos": [round(px, 2), round(roof + 0.7, 2), round(py, 2)], "warm": rng.random() < 0.5})
            x += width + rng.choice((0.25, 0.3, 0.4, 1.6))
            count += 1
        return count


    def base(self, b, side):
        """A base as a place: docking pads at the spawn points, vents and chevrons around the Core, cable channels to
        the shop bay and the respawn cradle, a landing grid before the cradle, kit and light around the rim."""
        cells = {c["name"]: c for c in _cells(self.cells, "base_floor")}
        if not cells or not self.near(b["x"], b["y"], self.radius + b["r"]):
            return 0
        bx, by, count = b["x"], b["y"], 0
        # Vents, chevrons and cable channels lie around the Core; the pads' pictures and the rim's stock keep to the plaza.
        cx, cy = self.options.get("cores", {}).get(b.get("team"), (bx, by))

        def flat(name, x, y, towards, width, opacity=1.0):
            # The picture's up points along `towards` (a map direction).
            n = math.hypot(*towards) or 1.0
            self.decal(cells[name], [x, 0.0, y], [0, -1, 0], [towards[0] / n, 0.0, towards[1] / n], depth=0.3, width=width, opacity=opacity, order=1)

        for p in b["spawns"]:
            flat("base_floor_05", p["x"], p["y"], (bx - p["x"], by - p["y"]), 2.7)
            count += 1
            self.scene["lights"].append({"kind": "point", "pos": [p["x"], 2.2, p["y"]], "color": [1.0, 0.92, 0.85], "candela": 16, "range": 4.0, "shadows": False, "volumetric": 0.3, "sourceRadius": 0.2})
        for k in range(8):
            a = k * math.pi / 4 + math.pi / 8
            x, y = cx + math.cos(a) * 7.6, cy + math.sin(a) * 7.6
            if self.walkable(x, y):
                flat("base_floor_06", x, y, (math.cos(a), math.sin(a)), 1.5)
            x, y = cx + math.cos(a + math.pi / 8) * 11.5, cy + math.sin(a + math.pi / 8) * 11.5
            if self.walkable(x, y) and side * math.cos(a + math.pi / 8) > -0.2:      # chevrons point out of the base, towards the lanes
                flat("base_floor_01", x, y, (-math.sin(a + math.pi / 8), math.cos(a + math.pi / 8)), 3.4, 0.9)
            count += 2
        # Cable channels from the Core to what it feeds, and a pad before each.
        for asset, pad in (("streetkit_respawn_cradle", "base_floor_04"), ("streetkit_base_shop_bay", "base_floor_00")):
            for mesh in self.scene["meshes"]:
                m = mesh["matrix"]
                if not mesh["asset"].startswith(asset) or math.hypot(m[12] - bx, m[14] - by) > b["r"] + 8:
                    continue
                dx, dy = m[12] - cx, m[14] - cy
                far = math.hypot(dx, dy)
                ux, uy = dx / far, dy / far
                t, last = 5.2, None
                while t < far:
                    x, y = cx + ux * t, cy + uy * t
                    if not self.walkable(x + ux * 2.0, y + uy * 2.0):
                        break
                    flat("base_floor_08", x + ux * 2.0, y + uy * 2.0, (-uy, ux), 4.0)
                    last = (x + ux * 2.0, y + uy * 2.0)
                    t += 4.05
                    count += 1
                if last:
                    px, py = last[0] - uy * 3.0, last[1] + ux * 3.0
                    if self.walkable(px, py):
                        flat(pad, px, py, (-ux, -uy), 3.4)
                        count += 1
        # Around the rim, on the deck: what a base keeps at hand.
        stock = [(k, w) for k, w in (("clutter_crate_stack_a", 1.5), ("clutter_barrels_a", 1.3), ("buildings_charging_rack_ultra", 3.1), ("clutter_crate_stack_a", 1.3), ("streetkit_vending_glow_ultra", 1.18)) if k in self.bounds]
        rng = random.Random(int(bx) * 13 + 7)
        for k in range(28):
            a = k * 2 * math.pi / 28 + 0.11
            rx, ry = math.cos(a), math.sin(a)
            x, y = bx + rx * (b["r"] + 2.3), by + ry * (b["r"] + 2.3)
            drop = math.atan2(rx * b["r"] * -side, -ry * b["r"])
            if (0.42 < drop < 0.89) or (1.17 < drop < 1.62) or not stock or rng.random() < 0.45:
                continue
            if not (1 < x < self.cols * self.cell - 1 and 1 < y < self.rows * self.cell - 1):
                continue
            if any(self.walkable(x + ox, y + oy) for ox in (-1.3, 0, 1.3) for oy in (-1.3, 0, 1.3)) or not self.free(x, y, 1.0):
                continue
            asset, width = rng.choice(stock)
            self.place(asset, x, y, math.degrees(math.atan2(-rx, -ry)), self.options.get("deck", 0.9), width=width)
            count += 1
        return count


    def scrap_heaps(self):
        """Companion metal salvage tucked behind each camp's scrap bin inside the 2.6 m alcove, off walkable ground."""
        bins = [m for m in self.scene["meshes"] if m["asset"] == "streetkit_camp_scrap_heap_ultra" and self.near(m["matrix"][12], m["matrix"][14])]
        count = 0
        for b in bins:
            bx, elev, by = b["matrix"][12], b["matrix"][13], b["matrix"][14]
            side = 1 if bx < self.cols * self.cell / 2 else -1
            # Two weathered industrial props from existing project assets fill the salvage bay behind the bin:
            # rusty steel oil drums away from the salvage winch, and a riveted boiler tank beside it.
            companions = (
                ("clutter_barrels_a", bx - 0.82 * side, by - 1.70, 22.0 * side, 0.62),
                ("streetkit_roof_tank_ultra", bx + 0.42 * side, by - 1.73, -35.0 * side, 0.88),
            )
            for asset, px, py, yaw, sc in companions:
                if asset not in self.bounds:
                    continue
                if any(self.walkable(px + ox, py + oy) for ox in (-0.6, 0.0, 0.6) for oy in (-0.6, 0.0, 0.6)):
                    continue
                self.place(asset, px, py, yaw, elev, scale=sc)
                count += 1
        return count


def dress(scene, decal_cells, bounds, focus, radius, options=None):
    options = options or {}
    d = Dresser(scene, decal_cells, bounds, focus, min(radius, options.get("reach", 46.0)), options)
    report = {}
    if options.get("southRow", True):
        report["south row buildings"] = d.south_row()
    report["scrap heaps"] = d.scrap_heaps()
    if options.get("clutter", True):
        report["clutter"] = d.clutter()
    if decal_cells:
        report["base"] = sum(d.base(b, 1 if b["x"] < d.cols * d.cell / 2 else -1) for b in options.get("bases", []))
        d.road()
        if options.get("walls", True):
            d.walls()
    scene["decals"] = scene.get("decals", []) + d.decals
    report["decals"] = len(d.decals)
    return report
