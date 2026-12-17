import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import type { MapData } from "@cyberlane/protocol";
import { planWorld, sampleField, type KitDims } from "../src/game/worldPlan.ts";
import { concourses, concourseFurniture } from "../src/game/world/plates/concourse.ts";
import { washCourtCounters, yardLandmarks } from "../src/game/world/plates/landmarks.ts";
import { summons, summonKind, terrainKind, terrainScale } from "../src/game/world/programs/objects.ts";
import { bayPoint } from "../src/game/world/shopPlan.ts";

test("only published summon subtypes select the deployable bodies", () => {
  for (const subtype of summons) assert.equal(summonKind({ kind: "drone", subtype }), subtype);
  assert.equal(summonKind({ kind: "operative", subtype: "clone" }), undefined);
  assert.equal(summonKind({ kind: "drone", subtype: "melee" }), undefined);
});

test("wall and enclosure pillars draw from the surviving zone's own blocking radius", () => {
  assert.equal(terrainKind("wall"), "pillar");
  assert.equal(terrainKind("zone"), undefined);
  for (const kind of ["pillar", "portal", "smoke", "brush"] as const) {
    for (const radius of [0.55, 0.65, 1.88, 4]) {
      const [width, height, depth] = terrainScale(kind, radius);
      assert.equal(width, radius);
      assert.equal(depth, radius);
      assert.ok(height > 0);
    }
  }
});

const kit: Record<string, KitDims> = JSON.parse(readFileSync(new URL("../../../art/world/world_table.json", import.meta.url), "utf8"));
delete kit._doc;
for (const id of ["district", "backstreet"]) {
  const map: MapData = JSON.parse(readFileSync(new URL(`../../../content/maps/${id}.json`, import.meta.url), "utf8"));
  test(`${id} concourses leave headroom and each arrivals hall has a dock and planting`, () => {
    const plan = planWorld(map, { kit });
    const volumes = concourses(map, plan);
    for (const p of volumes.filter(p => p.bottom < 3.1)) {
      for (const u of [-0.5, 0, 0.5]) for (const v of [-0.5, 0, 0.5]) {
        const [x,z] = bayPoint(p,p.width*u,p.depth*v);
        assert.ok(sampleField(plan.walk,x,z)>0.18);
      }
    }
    const furniture = concourseFurniture(volumes);
    assert.equal(furniture.filter(p => p.kind === "truck").length, map.bases.length);
    assert.ok(furniture.every(p => (p.elevation ?? 0) >= 3.1));
    const counters = [...washCourtCounters(map, plan), ...yardLandmarks(map, plan)].filter(p => p.counter);
    assert.equal(counters.length,map.camps.length);
    for (const p of counters) {
      for (const u of [-0.51, 0, 0.51]) for (const v of [-p.depth / 2, 0, p.depth / 2 + 0.41]) {
        const [x, z] = bayPoint(p, p.width * u, v);
        assert.ok(sampleField(plan.walk, x, z) > 0, p.kind);
      }
    }
    for (const c of map.camps) {
      assert.ok(counters.some(p => Math.abs(p.x-c.x)<10 && Math.abs(p.y-c.y)<9), c.id);
    }
  });
}
