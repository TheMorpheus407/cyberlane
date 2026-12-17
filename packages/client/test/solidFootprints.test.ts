import assert from "node:assert/strict";
import { test } from "node:test";
import type { MapData } from "@cyberlane/sim";
import district from "../../../content/maps/district.json" with { type: "json" };
import backstreet from "../../../content/maps/backstreet.json" with { type: "json" };
import table from "../../../art/world/world_table.json" with { type: "json" };
import { planWorld, type KitDims } from "../src/game/worldPlan.ts";
import { buildingPlaces } from "../src/game/world/buildings/layout.ts";
import { shopPlan } from "../src/game/world/shopPlan.ts";
import { fitSolid, kitVolume, occupiedCells, sceneryGrid } from "../src/game/world/solidFootprints.ts";
import { surveySolids } from "../src/game/world/solidSurvey.ts";
import { lowerCityPlaces } from "../src/game/world/buildings/lowerCity.ts";

const kit = Object.fromEntries(Object.entries(table).filter(([k]) => k !== "_doc")) as unknown as Record<string, KitDims>;

test("a thin corner entering a core cell counts, including on an elevated or rotated object", () => {
  const open = new Uint8Array([0, 0, 0, 1]);
  const grid = { cols: 2, rows: 2, open, nav: open, cell: .5 };
  const v = { x: .4, y: .52, yaw: 0, width: .2, depth: .05, bottom: 3.47 };
  assert.deepEqual(occupiedCells(grid, v), []);
  assert.deepEqual(occupiedCells(grid, { ...v, x: .401 }), [3]);
  const rotated = { ...v, x: .44, y: .59, yaw: Math.PI / 4 };
  assert.deepEqual(occupiedCells(grid, rotated), [3]);
  assert.equal(fitSolid(grid, rotated, 0), null);
  const fitted = fitSolid(grid, rotated, 1);
  assert.ok(fitted);
  assert.deepEqual(occupiedCells(grid, fitted), []);
  assert.equal(fitted.yaw, rotated.yaw);
});

test("off-centre kit pivots rotate the entire measured footprint", () => {
  const dims: KitDims = { dims: [2,1,4], bbox_min: [0,0,0], bbox_max: [2,1,4] };
  const volume = kitVolume({ part: "test", layer: "base", x: 10, y: 10, yaw: Math.PI / 2,
    sx: 2, sy: 3, sz: 1, elev: 1, solid: false }, dims);
  assert.deepEqual([volume.x, volume.y, volume.width, volume.depth, volume.height], [12,8,4,4,4]);
});

for (const raw of [district, backstreet]) {
  test(raw.name + " has no standing scenery intersecting the core's walkable area", () => {
    const map = raw as unknown as MapData;
    const plan = planWorld(map, { kit });
    const grid = sceneryGrid(map);
    const places = buildingPlaces(map, plan, kit, shopPlan(map, plan, kit));
    assert.deepEqual(surveySolids(grid, plan, kit, places, lowerCityPlaces(map, places), map).crossings, []);
    for (const kind of ["credence","kestrel","longwave","bao","vehicle","planter","bench","tenement","courtyard","corner-house","substation","kiosk"]) {
      assert.ok(places.some(p => p.kind === kind), kind);
    }
    for (const base of map.bases) {
      const oldHall = { x: base.x, y: base.y - 7.55, yaw: .1, width: 9.65, depth: 1.9 };
      assert.ok(occupiedCells(grid, oldHall).length > 20, "old arrivals hall can be walked through");
      assert.ok(places.some(p => p.kind === "credence" && p.y < base.y && Math.hypot(p.x-base.x,p.y-base.y) < base.r+10));
    }
  });
}
