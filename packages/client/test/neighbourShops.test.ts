import assert from "node:assert/strict";
import { test } from "node:test";
import { neighbourShops } from "../src/game/world/buildings/neighbourShops.ts";
import { envelopes } from "../src/game/world/buildings/dimensions.ts";
import type { BuildingPlace } from "../src/game/world/buildings/layout.ts";

test("service counters around a crossing keep one ticket office and respect the original lots", () => {
  const [width,depth,height] = envelopes["transit-booth"];
  const stops: BuildingPlace[] = [[0,0],[12,0],[0,12],[12,12],[120,0]].map(([x,y]) => ({
    x, y, width, depth, height, bottom:.79, yaw:.4, kind:"transit-booth",
  }));
  const original = stops.map(s => ({...s}));
  neighbourShops(stops,stops.slice(1));
  assert.deepEqual(stops[0],original[0]);
  assert.deepEqual(stops[4],original[4]);
  assert.equal(new Set(stops.slice(0,4).map(s => s.kind)).size,4);
  for (const s of stops) {
    assert.ok(s.width <= width+1e-8 && s.depth <= depth+1e-8 && s.height <= height+1e-8);
    const [w,d,h] = envelopes[s.kind];
    assert.ok(Math.abs(s.width/w-s.depth/d) < 1e-8 && Math.abs(s.height/h-s.depth/d) < 1e-8);
  }
});
