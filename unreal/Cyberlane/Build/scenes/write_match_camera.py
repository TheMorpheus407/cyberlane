"""Writes the staging files of the match-camera frames: lane-look.json, lane-middle.json, lane-base.json, lane-node.json.

    python3 unreal/Cyberlane/Build/scenes/write_match_camera.py <dumped scene.json>     (from the worktree root)

The kit added along the kerbs is computed from the dump's walkable grid, so it never stands on the playable area.
"""
import json, sys
D = "unreal/Cyberlane/Build/scenes/"
NEON, BOLLARD, BEACON = "streetkit_street_lamp_neon_ultra", "streetkit_street_bollard_lamp_ultra", "fixtures_inset_beacon"
BENCH, PLANTER, VEND, BIKE, SIGN = "furniture_bench_ultra", "furniture_planter_rain_ultra", "streetkit_vending_glow_ultra", "streetkit_street_bike_ultra", "streetkit_neon_signboard_ultra"

scene = json.load(open(sys.argv[1] if len(sys.argv) > 1 else "tmp/unreal/lane/scene.json"))
g = scene["map"]; cells = bytearray(); v = 0
for run in g["walk"]:
    cells += bytes([v]) * run; v ^= 1
def walkable(x, y):
    c, r = int(x / g["cell"]), int(y / g["cell"])
    return 0 <= c < g["cols"] and 0 <= r < g["rows"] and cells[r * g["cols"] + c] == 1
def kerb(x, y, dx, dy, back=0.55):
    """From a walkable point, the first point off the walkable area in a direction, `back` metres beyond the kerb."""
    t = 0.0
    while t < 40 and (walkable(x + dx * t, y + dy * t) or (back > 0 and any(walkable(x + dx * (t + back + o) + px, y + dy * (t + back + o) + py) for o in (-0.5, 0, 0.6) for px, py in ((0, 0), (0.6 * dy, 0.6 * dx), (-0.6 * dy, -0.6 * dx))))): t += 0.1
    return round(x + dx * (t + back), 2), round(y + dy * (t + back), 2)

look = {
  "_doc": "The match camera's wet neon night, laid over scenes/night.json. A dark neutral street that takes its colour from the lights: one coloured spot per shop front, masts that throw pools onto the road, small lights set into the kerb line; figures carry a rim and a ring in their team's colour.",
  "env": {"exposure": 0.35, "moonLux": 0.4, "moonColor": [0.55, 0.66, 1.0], "skyIntensity": 0.38, "skyColor": [0.34, 0.38, 0.5],
          "fogDensity": 0.012, "fogFalloff": 0.10, "fogExtinction": 0.6, "bloom": 0.55, "bloomSize": 5.0, "vignette": 0.45,
          "localHighlights": 0.72, "localShadows": 0.85, "filmShoulder": 0.32, "filmToe": 0.5, "contrast": 1.06, "saturation": 1.08},
  "materialScalars": {"EmissiveStrength": 1.5},
  "assetMaterials": {BEACON: {"scalars": {"EmissiveStrength": 0.5}}},
  "lightScale": 1.6,
  "rain": "mesh", "rainDrops": 3200, "rainStrength": 0.8,
  "figureToon": {"scalars": {"Key": 1.6}},
  "frontLights": {"candela": 850, "range": 17, "height": 4.8, "out": 2.4, "cone": 64, "volumetric": 1.2},
  "lampLights": {
    # A staged neon mast lights the road as the layout's own masts do (dump_scene.ts LAMPS: a point of 160 cd, times
    # night.json's 0.45 and this file's 1.6, gives 15 lux on the road below it): thrown 5 m out over the road, 1200 cd
    # give 16 lux where the pool lands. 5200 cd over 24 m burned fronts, signs, benches and the deck white;
    # the wider source keeps what stands next to the head from clipping. Cyan as the layout's
    # masts and sodium amber; never pink, which beside SIRENE's pink front read as one burnt blot.
    NEON: {"kind": "spot", "at": 0.95, "reach": 0.5, "throw": 1.7, "cone": 55, "innerCone": 30, "candela": 1200, "range": 12, "shadows": True, "volumetric": 0.6, "sourceRadius": 0.4,
           "colors": [[0.40, 0.85, 1.0], [1.0, 0.62, 0.32]]},
    BOLLARD: {"kind": "point", "at": 0.85, "candela": 150, "range": 7, "shadows": False, "volumetric": 0.3, "color": [1.0, 0.66, 0.34], "sourceRadius": 0.08},
    BEACON: {"kind": "point", "at": 5.0, "candela": 4, "range": 2.5, "shadows": False, "volumetric": 0.0, "color": [0.4, 0.85, 1.0], "sourceRadius": 0.04},
  },
  "lights": [
    # The figures' key: the browser client's (toon.ts), from the left and the camera's side, 35 degrees up. It casts
    # the figures' shadows on themselves; the drawn look (figureToon) cuts its light into bands.
    {"kind": "directional", "figuresOnly": True, "dir": [0.68, -0.58, -0.45], "lux": 3.6, "color": [1.0, 0.97, 0.92], "shadows": True},
    {"kind": "directional", "figuresOnly": True, "dir": [-0.3, -0.45, 0.84], "lux": 2.2, "color": [0.65, 0.8, 1.0]},
  ],
}
json.dump(look, open(D + "lane-look.json", "w"), indent=1)

def fig(i, x, y, facing, team, **k): return dict(id=i, x=x, y=y, facing=facing, team=team, **k)
def wave(x0, y0, team, direction):
    """A lane wave marching along +x (direction 1) or -x: three melee in front, three ranged behind, a siege drone last."""
    f = 90 if direction > 0 else 270
    out = []
    for k in range(3): out.append(fig("drone_melee", x0, y0 + (k - 1) * 1.5, f, team, clip="move", ring=0.5))
    for k in range(3): out.append(fig("drone_ranged", x0 - direction * 2.0, y0 + (k - 1) * 1.7 + 0.3, f, team, clip="move", ring=0.45))
    out.append(fig("drone_siege", x0 - direction * 4.4, y0, f, team, clip="move", ring=0.8))
    return out
def span(a, b, step): return [a + i * step for i in range(int((b - a) / step) + 1)]
def road_row(asset, xs, lane_y, dy, inset, **k):
    out = []
    for x in xs:
        px, py = kerb(x, lane_y, 0, dy, -inset)
        if abs(lane_y - py) < 9: out.append(dict(asset=asset, x=px, y=py, facing=0, onRoad=True, **k))
    return out

middle = {
  "_doc": "District, the bottom lane's middle at the match camera: the ten Operatives between two waves of Drones.",
  "include": "lane-look.json",
  "camera": {"focusX": 120, "focusY": 124.4, "distance": 24, "aspect": 2.3889},
  "radius": 75,
  "figures": [
    fig("sudo", 117.2, 124.6, 90, "A"), fig("halo", 114.6, 122.2, 100, "A"), fig("lux", 113.8, 126.8, 80, "A"),
    fig("oma", 111.2, 124.2, 90, "A"), fig("volty", 116.6, 128.0, 70, "A"),
    fig("hush", 123.0, 124.6, 270, "B"), fig("magpie", 125.4, 122.2, 260, "B"), fig("mvp", 126.2, 126.8, 280, "B"),
    fig("opal", 128.8, 124.2, 270, "B"), fig("afk", 123.4, 128.0, 290, "B"),
  ] + wave(107.6, 124.6, "A", 1) + wave(132.4, 124.6, "B", -1),
  # No masts of our own along the lane: the layout lights it (its masts, bollards and lanterns, the fronts' spots),
  # and the two that stood here met UNCLE BAO'S and SIRENE's fronts (stage_scene.py refuses them now).
  "props": road_row(BEACON, span(103, 137, 4.0), 124.5, -1, 0.75) + road_row(BEACON, span(105, 137, 4.0), 124.5, 1, 0.75),
}
json.dump(middle, open(D + "lane-middle.json", "w"), indent=1)

base = {
  "_doc": "District, base A at the match camera: the Core, the shop bay, the respawn cradle, five Operatives at the spawn points and a wave leaving for the lane.",
  "include": "lane-look.json",
  "camera": {"focusX": 14.5, "focusY": 70.8, "distance": 27, "aspect": 2.3889},
  "radius": 80,
  "figures": [fig("sudo", 15.0, 75.0, 90, "A"), fig("halo", 12.0, 70.0, 80, "A"), fig("lux", 12.0, 80.0, 100, "A"),
              fig("oma", 9.0, 73.0, 90, "A"), fig("volty", 9.0, 77.0, 90, "A")] + wave(30.5, 83.5, "A", 1),
  # The base is lit by the layout alone, as base B always was: its masts, bollards and lanterns around the rim
  # (lampSites), the pads' and the shop's own lights, the Core's. This still once added a ring of twelve masts on a
  # circle around the old Core with 5200 cd spots, and two 1500 cd spots on the shop and the respawn cradle: they
  # doubled the layout's lamps, stood inside the shop terminal, the CREDENCE bank and four houses, burned the
  # cradle and the shop white and made the two bases look different.
}
json.dump(base, open(D + "lane-base.json", "w"), indent=1)

node = {
  "_doc": "District, team A's outer Node on the bottom lane at the match camera, beside Higgsfield's shop: team B's wave and three Operatives push it, team A defends.",
  "include": "lane-look.json",
  "camera": {"focusX": 91.5, "focusY": 123.4, "distance": 24, "aspect": 2.3889},
  "radius": 75,
  "figures": [fig("sudo", 86.0, 126.4, 95, "A"), fig("oma", 84.6, 122.0, 85, "A"), fig("halo", 89.6, 120.8, 100, "A"),
              fig("hush", 98.6, 124.8, 270, "B"), fig("mvp", 101.0, 122.2, 265, "B"), fig("afk", 100.4, 127.6, 280, "B")]
             + wave(95.6, 124.4, "B", -1) + wave(80.0, 123.6, "A", 1),
  # No masts of our own (see middle): the two that stood here met a rain planter and the BAO annex with SIRENE's blade.
  "props": road_row(BEACON, span(74, 108, 4.0), 123.5, -1, 0.75) + road_row(BEACON, span(76, 108, 4.0), 123.5, 1, 0.75),
}
json.dump(node, open(D + "lane-node.json", "w"), indent=1)
# The whole map for a match that plays (remote.sh live, the game itself): the look, the kit of the two lane frames, no
# staged figures and no structures of the dump (both come from the match's frame).
live = {
  "_doc": "District, the whole map for a match that plays: the match camera's look; figures and structures come from the frame.",
  "include": "lane-look.json",
  "camera": {"focusX": 120, "focusY": 75, "distance": 24, "aspect": 2.3889},
  "radius": 400,
  "rigged": False,
  "dress": {"reach": 400},      # wear and clutter over the whole map, not only around one still's focus
  "props": middle["props"] + node["props"],
}
json.dump(live, open(D + "live.json", "w"), indent=1)
print("ok", len(middle["props"]), len(node["props"]))
