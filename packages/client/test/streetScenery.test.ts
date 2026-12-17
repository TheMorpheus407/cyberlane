import { spatialCells } from "../src/game/world/spatialCells.ts";
import assert from "node:assert/strict";
import { test } from "node:test";
import type { MapData, StructureView } from "@cyberlane/sim";
import district from "../../../content/maps/district.json" with { type: "json" };
import backstreet from "../../../content/maps/backstreet.json" with { type: "json" };
import table from "../../../art/world/world_table.json" with { type: "json" };
import { exactDistance, planWorld, ROOF_Y, type KitDims } from "../src/game/worldPlan.ts";
import { bayBounds, bayPoint, occupiedSites, overlaps, rooftopPlan, shopPlan } from "../src/game/world/shopPlan.ts";
import { accessPlan } from "../src/game/world/accessPlan.ts";
import { streetPlan } from "../src/game/world/streetPlan.ts";
import { utilityPlan } from "../src/game/world/utilityPlan.ts";
import { fixturePlan } from "../src/game/world/fixtures.ts";
import { furniturePlan } from "../src/game/world/furniturePlan.ts";
import { galleryPlan } from "../src/game/world/galleryPlan.ts";
import { structureLightsNear } from "../src/game/world/structureLightPlan.ts";
import { qualityPreference, worldQuality } from "../src/game/render/quality.ts";

const kit = Object.fromEntries(Object.entries(table).filter(([k]) => k !== "_doc")) as unknown as Record<string, KitDims>;

for (const data of [district, backstreet]) {
  test(data.name + " keeps shopfronts, roof plant and street furniture on closed ground", () => {
    const map = data as unknown as MapData;
    const plan = planWorld(map, { kit });
    const shops = shopPlan(map, plan, kit), props = furniturePlan(map, plan, kit, shops);
    const roofs = rooftopPlan(plan, shops);
    const utilities = utilityPlan(map, plan, kit, [...shops, ...props].map(bayBounds));
    assert.ok(utilities.length > 0);
    assert.deepEqual(shopPlan(map, plan, kit), shops);
    assert.deepEqual(furniturePlan(map, plan, kit, shops), props);
    for (const kind of ["bench", "planter", "truck"]) assert.ok(props.some(p => p.kind === kind));
    assert.ok(shops.some(s => s.brand === "credence") && roofs.length > 0);
    const occupied = occupiedSites(plan, kit);
    for (const b of [...shops, ...props, ...utilities]) {
      const bounds = bayBounds(b);
      assert.equal(overlaps(bounds, occupied), false);
      occupied.push(bounds);
    }
    for (const b of [...shops, ...props, ...utilities, ...roofs.map(r => ({ ...r, height: r.height + r.base }))]) {
      for (const u of [-0.5, -0.25, 0, 0.25, 0.5]) for (const v of [-0.5, 0, 0.5]) {
        const [x, y] = bayPoint(b, u * b.width, v * b.depth);
        for (const sweep of [0, 0.4, 0.78, 1.2]) assert.ok(exactDistance(map, x, y - (b.height + ROOF_Y) * sweep) > 0);
      }
    }
    for (const gallery of galleryPlan(map)) {
      for (const u of [-0.5, 0.5]) for (const v of [-0.5, 0.5]) {
        const [x, y] = bayPoint({ ...gallery, height: 0 }, gallery.width * u, gallery.depth * v);
        assert.ok(exactDistance(map, x, y) < 0);
      }
    }
    const covers = accessPlan(map, streetPlan(map, plan.placements), plan.walk);
    assert.ok(covers.some(c => c.kind === "grate") && covers.some(c => c.kind === "manhole"));
    for (const c of covers) assert.ok(exactDistance(map, c.x, c.y) < -Math.hypot(c.width, c.depth) / 2);
    const fixtures = fixturePlan(plan.placements);
    assert.ok(fixtures.size > 20);
    assert.deepEqual([...fixtures.values()].sort().filter((v, i, a) => i === 0 || v !== a[i - 1]), ["amber", "blue"]);
    for (const wall of fixtures.keys()) assert.equal(wall.layer, "wall");
  });
}

test("only a visible standing structure can cast a team reflection", () => {
  const lamp = { x: 0, y: 0, kind: "node", team: "A", status: "up", visible: true, vulnerable: false } as const;
  const entries: Pick<StructureView, keyof typeof lamp>[] = [
    { ...lamp, x: 1, status: "down" }, { ...lamp, y: 1, visible: false }, { ...lamp, y: 3 }, { ...lamp, x: 8 },
  ];
  assert.deepEqual(structureLightsNear(entries, 1, 1), [entries[2], entries[3]]);
  assert.deepEqual(structureLightsNear(entries, 8, 1), [entries[3], entries[2]]);
  assert.deepEqual(structureLightsNear(entries, 100, 100), []);
});

test("saved quality overrides adapter selection and unknown preferences fall back to automatic", () => {
  assert.equal(qualityPreference("unknown"), "auto");
  assert.equal(worldQuality("auto", "ANGLE NVIDIA RTX 5090"), "high");
  assert.equal(worldQuality("auto", "Intel Iris Xe"), "medium");
  assert.equal(worldQuality("auto", "SwiftShader"), "low");
  assert.equal(worldQuality("low", "NVIDIA RTX"), "low");
});


test("cell batches retain every source and floor negative map coordinates", () => {
  const a = { x: -0.1, y: 10 }, b = { x: 0, y: 10 }, c = { x: 39.9, y: 39.9 };
  assert.deepEqual(spatialCells([a, b, c], 40), [[a], [b, c]]);
  assert.deepEqual(spatialCells([], 40), []);
});
