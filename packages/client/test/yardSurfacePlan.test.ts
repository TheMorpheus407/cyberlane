import assert from "node:assert/strict";
import test from "node:test";
import type { MapData } from "@cyberlane/protocol";
import district from "../../../content/maps/district.json" with { type: "json" };
import backstreet from "../../../content/maps/backstreet.json" with { type: "json" };
import { serviceCourt, yardSurfacePlan } from "../src/game/world/yardSurfacePlan.ts";

test("each service court samples its own flush floor under the live camp or objective", () => {
  const map = district as unknown as MapData;
  const plan = yardSurfacePlan(map);
  assert.ok(plan);
  const all = [...map.camps, ...map.objectives];
  assert.equal(plan.regions.length, all.length);
  for (const c of all) {
    const i: number = plan.lookup[Math.floor(c.y) * map.width + Math.floor(c.x)] - 1;
    assert.equal(plan.regions[i]?.x, c.x);
    assert.equal(plan.regions[i]?.z, c.y);
    assert.equal(plan.regions[i]?.stock, serviceCourt(c)?.tile);
  }
  assert.equal(new Set(plan.regions.map(s => s.stock)).size, 8);
  assert.equal(plan.lookup[0], 0);
  assert.equal(yardSurfacePlan(backstreet as unknown as MapData), null);
});
