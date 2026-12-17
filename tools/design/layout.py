#!/usr/bin/env python3
"""Single source of both map layouts, in diagram pixels (0.1 m per pixel).

Read by the drawing scripts (draw_district.py, draw_maps.py) and by export_maps.py, which writes
content/maps/*.json for the rules core. Change coordinates here and nowhere else, then run
`python3 tools/design/export_maps.py` and the drawing scripts.

Each layout stores the left half (and, for District, the top half); the consumers mirror it. Entries under
"game only" are not drawn; they exist for the rules core (spawns, footprints)."""
from types import SimpleNamespace

METRES_PER_PIXEL = 0.1

# ---- District (4v4), layout v4 --------------------------------------------------------------------------------
_RING = {"R1": (650, 470), "R2": (1010, 440), "R3": (1070, 750), "R6": (560, 750)}   # top loop; bottom loop mirrored
DISTRICT = SimpleNamespace(
    W=2400, H=1500,
    # widths of the drawn strokes; a stroke of width w is a chain of capsules with radius w / 2
    LANE_WIDTH=124, ALLEY_WIDTH=50, LINK_WIDTH=40, TRENCH_WIDTH=120,
    POCKET_RADIUS=52, PIT_RADIUS=105, BASE_RADIUS=200,
    TOP_LANE=[(330, 610), (480, 330), (900, 262), (1200, 250)],
    RING=_RING,
    ALLEYS_TOP=[[_RING["R6"], _RING["R1"], _RING["R2"], _RING["R3"]],                 # loop edge
                [(640, 292), _RING["R1"]],                                              # inner lane entrance
                [(1010, 256), _RING["R2"]],                                             # outer lane entrance
                [_RING["R2"], (1200, 470)]],                                            # to the relay pit
    ALLEYS_MID=[[_RING["R6"], _RING["R3"], (1200, 750)]],                             # cross alley - trench
    TRENCH=[(1200, 250), (1200, 1250)],
    PITS=[(1200, 470), (1200, 1030)],
    BASE=(230, 750),
    # The Core stands at the plaza's front, towards the lanes' mouths; the home area (healing, shop, sortie) is a disc
    # around the spawn pads at the plaza's back. 13 m lie between the home area's edge and the Core's centre: more
    # than the longest basic attack reaches.
    CORE=(340, 750), HOME=(120, 750), HOME_RADIUS=90,
    NODES_TOP=[((530, 312), "inner"), ((880, 262), "outer")],
    CAMPS_TOP=[((735, 600), "discs", "ESCORT", False), ((840, 392), "strays", "", False),
               ((915, 610), "vendor", "OVERCLOCK", False)],
    CAMPS_BOTTOM=[((735, 1500 - 600), "hounds", "BITE", False), ((840, 1500 - 392), "strays", "", False),
                  ((915, 1500 - 610), "strays", "", False)],
    # pocket links to the nearest path (top half; mirrored to the bottom half and to the right)
    LINKS=[[(735, 600), (612, 600)], [(840, 392), (840, 455)], [(915, 610), (915, 750)]],
    BRUSH_TOP=[(668, 380), (1040, 350), (1128, 330), (1100, 560)],
    BRUSH_MID=[(1010, 750), (1200, 750)],
    BRUSH_HALF=(42, 22),
    OBJECTIVES=[((1200, 470), "relay", "RELAY", "team vision + income while held"),
                ((1200, 1030), "wrecker", "WRECKER", "the mech joins a lane for its captor")],
    # game only: Operative spawn points of team A inside the home area at the plaza's back
    SPAWNS=[(120, 700), (120, 800), (90, 730), (90, 770), (150, 750)],
)

# ---- Backstreet (1v1, 2v2) ------------------------------------------------------------------------------------
BACKSTREET = SimpleNamespace(
    W=2400, H=820,
    LANE_WIDTH=190, ALLEY_WIDTH=46, BASE_RADIUS=180,
    LANE=[(300, 420), (2100, 420)],
    # The Drones' way along the lane (`route` in the map file): it starts 8 m in front of the own Core and ends 8 m in
    # front of the enemy's. The drawn lane above (`waypoints`) runs on behind both Cores into the plazas.
    ROUTE=[(430, 420), (1970, 420)],
    # side loops of the left half; mirrored to the right
    LOOPS=[[(790, 330), (790, 170), (1050, 170), (1050, 330)], [(790, 510), (790, 670), (1050, 670), (1050, 510)]],
    BASE=(220, 420),
    # Core in front, home area behind, 13 m between them, as on District.
    CORE=(350, 420), HOME=(130, 420), HOME_RADIUS=90,
    NODES=[((470, 420), "inner"), ((720, 420), "middle"), ((1010, 420), "outer")],
    BRUSH=[(1140, 325), (1140, 515), (920, 170), (920, 670)],
    BRUSH_HALF=(45, 22),
    # game only
    SPAWNS=[(110, 380), (110, 460), (80, 420), (140, 340), (140, 500)],
)
