// The map built from the world kit against the core's navigation grid, on both maps: every open cell shows floor
// and nothing solid, every blocked cell shows no floor, every solid part stands on blocked cells, the contour carries
// wall fronts all the way round, cover cells carry grass. What is checked is what the shaders draw (the fields as
// 8-bit textures with the kit shader's clips), see src/game/worldCheck.ts.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { BalanceData, MapData } from "@cyberlane/sim";
import { buildGrid } from "@cyberlane/sim";
import balance from "../../../content/balance.json" with { type: "json" };
import backstreet from "../../../content/maps/backstreet.json" with { type: "json" };
import district from "../../../content/maps/district.json" with { type: "json" };
import kitTable from "../../../art/world/world_table.json" with { type: "json" };
import { checkPlan } from "../src/game/worldCheck.ts";
import type { KitDims } from "../src/game/worldPlan.ts";
import { exactDistance, planWorld, sampleField, simplifyLoop, traceLoops, walkField } from "../src/game/worldPlan.ts";

const kit = Object.fromEntries(Object.entries(kitTable).filter(([k]) => k !== "_doc")) as unknown as Record<string, KitDims>;
const bal = balance as unknown as BalanceData;

function gridOf(map: MapData) {
  const footprints = map.structures.map((s) => ({ x: s.x, y: s.y, r: bal.structures[s.kind].radius }));
  return buildGrid(map, footprints);
}

for (const [name, data] of [
  ["district", district],
  ["backstreet", backstreet],
] as const) {
  test(`${name}: the built map matches the core's navigation grid`, () => {
    const map = data as unknown as MapData;
    const t0 = performance.now();
    const plan = planWorld(map, { kit, objectiveRadius: { relay: bal.objectives.relay?.radius ?? 1.5, wrecker: bal.objectives.wrecker?.neutral?.radius ?? 2 } });
    const planMs = performance.now() - t0;
    const r = checkPlan(map, gridOf(map), plan, kit);
    console.log(
      `${name}: plan ${planMs.toFixed(0)} ms, ${plan.placements.length} parts, ${plan.loops.length} wall loops; cells ${r.cells} (open ${r.openCells}, blocked ${r.blockedCells}); ` +
        `open without floor ${r.openWithoutFloor}, open under roof ${r.openUnderRoof}, open under wall ${r.openUnderWall}, blocked with floor ${r.blockedWithFloor}; ` +
        `edge band (within 0.1 m): ${JSON.stringify(r.band)}; solid parts ${r.solidParts}, on open cells ${r.solidOnOpen.length} ${JSON.stringify(r.solidOnOpen.slice(0, 5))}; ` +
        `contour with wall fronts ${(r.contourCovered * 100).toFixed(2)} % of ${r.contourPoints} points; cover cells ${r.coverCells}, without grass ${r.coverWithoutGrass}, grass off cover ${r.grassOffCover}; ` +
        `largest field error at the edge ${r.fieldError.toFixed(3)} m`,
    );
    console.log(`${name}: parts ${JSON.stringify(r.placements)}`);
    assert.equal(r.openWithoutFloor, 0, "open cells without floor");
    assert.equal(r.openUnderRoof, 0, "open cells under a roof");
    assert.equal(r.openUnderWall, 0, "open cells under a wall");
    assert.equal(r.blockedWithFloor, 0, "blocked cells showing floor");
    assert.deepEqual(r.solidOnOpen, [], "solid parts on walkable cells");
    assert.ok(r.contourCovered > 0.995, `wall fronts along ${(r.contourCovered * 100).toFixed(2)} % of the contour`);
    assert.equal(r.coverWithoutGrass, 0, "cover cells without grass");
    assert.equal(r.grassOffCover, 0, "grass on open cells outside cover");
    // The drawn field rounds sharp block corners by up to half a sample (0.125 m); no cell changes sides for it.
    assert.ok(r.fieldError < 0.15, `field error ${r.fieldError}`);
    // Machine bays replace the loose kit props. Only the salvage hoist needs a separate cage.
    const count = (part: string): number => plan.placements.filter((p) => p.part === part).length;
    assert.equal(count("camp_pad"), map.camps.length);
    const tells = plan.placements.filter((p) => p.part.startsWith("camp_") && p.part !== "camp_pad").length;
    assert.equal(tells,map.camps.filter(c => c.type === "hounds").length,"a salvage cage for each hoist");
    assert.equal(count("shop_mark"), 2);
    assert.equal(count("shop_terminal"), 2, "a terminal behind each shop mark");
    assert.equal(count("respawn_cradle"), 2, "a re-entry cradle per base");
    assert.equal(count("base_ring_30deg"), 24);
  });
}

test("the contour: loops close, walkable on the right, simplified within 3 cm of the field's zero line", () => {
  const map = district as unknown as MapData;
  const f = walkField(map);
  const loops = traceLoops(f);
  assert.ok(loops.length > 5);
  let worst = 0;
  for (const raw of loops) {
    const loop = simplifyLoop(raw, 0.03);
    const n = loop.length / 2;
    for (let k = 0; k < n; k++) {
      const ax = loop[k * 2];
      const ay = loop[k * 2 + 1];
      const bx = loop[((k + 1) % n) * 2];
      const by = loop[((k + 1) % n) * 2 + 1];
      const l = Math.hypot(bx - ax, by - ay);
      if (l < 0.2) continue;
      const mx = (ax + bx) / 2;
      const my = (ay + by) / 2;
      // Right of the direction is walkable, left is blocked.
      const rx = -(by - ay) / l;
      const ry = (bx - ax) / l;
      assert.ok(sampleField(f, mx + rx * 0.2, my + ry * 0.2) < sampleField(f, mx - rx * 0.2, my - ry * 0.2));
      worst = Math.max(worst, Math.abs(exactDistance(map, mx, my)));
    }
  }
  // Straight runs and arcs are within the 3 cm of the simplification; sharp block corners are rounded by the 0.25 m
  // field to about a third of a sample.
  console.log(`contour: segment midpoints at most ${worst.toFixed(3)} m off the exact edge`);
  assert.ok(worst < 0.12, `segment midpoints up to ${worst.toFixed(3)} m off the exact edge`);
});
