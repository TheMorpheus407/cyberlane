import assert from "node:assert/strict";
import { test } from "node:test";
import type { MapData } from "@cyberlane/protocol";
import worldTable from "../../../art/world/world_table.json" with { type: "json" };
import drawnTable from "../../../art/world/kit_drawn.json" with { type: "json" };
import { kitDrawn } from "../scripts/groundAudit/kitDrawn.ts";
import type { BuildingPlace } from "../src/game/world/buildings/layout.ts";
import type { LampSite } from "../src/game/world/lampSites.ts";
import { place, type KitDims, type Placement } from "../src/game/world/placements.ts";
import {
  clearStreetPieces, DOOR_CLEAR, kitSolid, LAMP_SPACING, penetration, reachInto, settleStreetKit, wallSolid, type Footprint,
} from "../src/game/world/streetClearance.ts";

const box = (x: number, y: number, width: number, depth: number, yaw = 0): Footprint => ({ x, y, width, depth, yaw });
const dims = (w: number, h: number, d: number): KitDims => ({ dims: [w, h, d], bbox_min: [-w / 2, 0, -d / 2], bbox_max: [w / 2, h, d / 2] }) as KitDims;
const kit: Record<string, KitDims> = { street_lamp_neon: dims(0.6, 2.2, 0.6), vending_glow: dims(1, 2, 0.8), sign_bao: dims(2, 1, 0.2), base_shop_bay: dims(5, 3, 2) };
const lamp = (x: number, y: number) => place("street_lamp_neon", "scenery", x, y, 0, { elev: 0.9, sx: 1, sy: 1, sz: 1, solid: true });

test("two footprints reach into each other by their smallest overlap, also when one is turned", () => {
  assert.equal(penetration(box(0, 0, 2, 2), box(3, 0, 2, 2)), 0);
  assert.ok(Math.abs(penetration(box(0, 0, 2, 2), box(1.5, 0, 2, 2)) - 0.5) < 1e-9);
  // A square turned by an eighth reaches further along the axes of the other.
  assert.ok(penetration(box(0, 0, 2, 2), box(2.2, 0, 2, 2, Math.PI / 4)) > 0.2);
  assert.equal(penetration(box(0, 0, 2, 2), box(2.5, 0, 2, 2, Math.PI / 4)), 0);
});

test("a lamp inside a house front steps aside by the shortest way that is free", () => {
  const house = box(0, 0, 4, 4);
  const [moved] = clearStreetPieces([lamp(0, 2.1)], kit, [house], () => true);
  assert.equal(penetration({ x: moved.x, y: moved.y, width: 0.6, depth: 0.6, yaw: 0 }, house) <= 0.1, true);
  assert.ok(Math.hypot(moved.x, moved.y - 2.1) <= 0.4 + 1e-9);
});

test("a piece with nowhere to stand is left out; what stands free keeps its place", () => {
  const house = box(0, 0, 4, 4);
  const pieces = [lamp(0, 2.1), lamp(8, 0)];
  const kept = clearStreetPieces(pieces, kit, [house], (_, moved) => !moved);
  assert.deepEqual(kept, [pieces[1]]);
});

test("two lamps in one spot become one lamp and its neighbour; signs and shop bays never move", () => {
  const bay = place("base_shop_bay", "scenery", 20, 0, 0, { elev: 0.9, sx: 1, sy: 1, sz: 1, solid: true });
  const sign = place("sign_bao", "scenery", 20, 1, 0, { elev: 2, sx: 1, sy: 1, sz: 1, solid: true });
  const out = clearStreetPieces([lamp(0, 0), lamp(0.1, 0), bay, sign, lamp(20, 0.5)], kit, [], () => true);
  assert.equal(out.length, 5);
  assert.deepEqual(out[0], lamp(0, 0));
  assert.ok(Math.hypot(out[1].x - out[0].x, out[1].y - out[0].y) >= 0.5 - 1e-9);
  assert.deepEqual([out[2], out[3]], [bay, sign]);
  // The lamp that stood in the shop bay stands outside it now.
  assert.ok(Math.abs(out[4].y) > 1.2 || Math.abs(out[4].x - 20) > 2.7);
});

// The shared clearance pass (settleStreetKit) on a street of its own: a lane from west to east, its north kerb at y = 10.
const street = {
  id: "clearance-test", name: "clearance test", width: 40, height: 30, walkable: [{ shape: "capsule", tag: "lane", ax: -5, ay: 13, bx: 45, by: 13, r: 3 }],
  bases: [], lanes: [], structures: [], camps: [], objectives: [], cover: [],
} as unknown as MapData;
const table = Object.fromEntries(Object.entries(worldTable).filter(([k]) => k !== "_doc")) as unknown as Record<string, KitDims>;
const deck = 0.895;
/** The kerb's rail, its street side (local +Z) to the south. */
const rail = (x: number) => place("frontage_rail_4m", "wall", x, 10, 0, { solid: true });
const bollard = (x: number, y: number) => place("street_bollard_lamp", "scenery", x, y, Math.PI, { elev: deck, sx: 1, sy: 1, sz: 1, solid: true });
const lantern = (x: number, y: number): LampSite => ({ x, y, yaw: 0, width: 0.44, depth: 0.44, height: 1.9, bottom: deck, amber: true });
const settle = (pieces: Placement[], lanterns: LampSite[] = [], streetscape: BuildingPlace[] = []) =>
  settleStreetKit(street, [rail(16), rail(20), rail(24)], table, { streetscape, lanterns, pieces });
const railTop = (p: Placement): number => {
  // The part of the rail above the deck lies 0.137 to 0.427 m behind its line (kit_drawn.json aboveDeck).
  const band = wallSolid(rail(20), table.frontage_rail_4m)!;
  return reachInto(kitSolid(p, table.street_bollard_lamp, "lamp"), band);
};

test("a bollard set on the rail's line steps back behind its posts and tube, by the shortest way", () => {
  const before = bollard(20, 9.58);
  assert.ok(railTop(before) > 0.2, "the tube runs through it");
  const { pieces } = settle([before]);
  assert.equal(pieces.length, 1);
  assert.ok(railTop(pieces[0]) <= -0.03, `clear of the rail by ${-railTop(pieces[0])}`);
  assert.ok(Math.hypot(pieces[0].x - 20, pieces[0].y - 9.58) <= 0.35);
  assert.ok(pieces[0].y < 9.58);
});

test("the lamps of every rule share one spacing: a second lamp at one corner goes, one a little too near steps along", () => {
  // Between two lanterns 5 m apart and in front of a house there is no place 3 m from both.
  const house: BuildingPlace = { kind: "kestrel", x: 20, y: 6.6, yaw: 0, width: 9, depth: 3.6, height: 3.9, bottom: deck };
  const corner = settle([bollard(20.5, 9.2)], [lantern(17.5, 9.2), lantern(22.5, 9.2)], [house]);
  assert.equal(corner.lanterns.length, 2);
  assert.equal(corner.pieces.length, 0);
  const near = settle([bollard(22.2, 9.2)], [lantern(20, 9.2)]);
  assert.equal(near.pieces.length, 1);
  assert.ok(Math.hypot(near.pieces[0].x - 20, near.pieces[0].y - 9.2) >= LAMP_SPACING.other - 1e-9);
  // Two bollards of one rule may stand closer than two lamps of different rules.
  const row = settle([bollard(20, 9.2), bollard(22.6, 9.2)]);
  assert.deepEqual(row.pieces.map(p => p.x), [20, 22.6]);
});

test("a lamp keeps out of a doorway: the middle of a front with its sign over the door", () => {
  const shop: BuildingPlace = { kind: "kestrel", x: 20, y: 7, yaw: 0, width: 4.6, depth: 3.6, height: 3.9, bottom: deck };
  const sign = place("sign_meridian", "scenery", 20, 8.9, 0, { elev: deck + 1.3, sx: 0.8, sy: 0.8, sz: 1, solid: true });
  const { pieces } = settle([sign, bollard(20.6, 9.25)], [], [shop]);
  const lamp = pieces.find(p => p.part === "street_bollard_lamp");
  assert.ok(lamp, "it steps aside rather than going");
  assert.ok(Math.abs(lamp.x - 20) >= DOOR_CLEAR + 0.22 - 1e-9, `${lamp.x}`);
  assert.deepEqual(pieces.find(p => p.part === "sign_meridian"), sign);
});

test("a slim lamp keeps a third of a metre from a bench, so its post does not rise out of the bench's back", () => {
  const bench: BuildingPlace = { kind: "bench", x: 20, y: 8.6, yaw: 0, width: 1.9, depth: 0.72, height: 0.95, bottom: deck };
  const { lanterns, streetscape } = settle([], [lantern(20.2, 7.95)], [bench]);
  assert.equal(streetscape.length, 1);
  assert.equal(lanterns.length, 1);
  const [l] = lanterns;
  // The bench's drawn back is its plot's north face at most: the lantern's south face stands 0.35 m clear of it.
  assert.ok(8.6 - 0.36 - (l.y + 0.22) >= 0.35 - 0.02 || Math.abs(l.x - 20) >= 0.95 + 0.22 + 0.33, `${l.x} ${l.y}`);
});

test("art/world/kit_drawn.json holds the bounds the scene draws (node packages/client/scripts/groundAudit/kitDrawn.ts writes it)", () => {
  assert.deepEqual(JSON.parse(JSON.stringify(kitDrawn())), drawnTable);
});
