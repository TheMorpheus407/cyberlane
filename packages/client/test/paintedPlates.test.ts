import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { readFileSync, readdirSync } from "node:fs";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import type { MapData } from "@cyberlane/protocol";
import type { KitDims } from "../src/game/worldPlan.ts";
import { shapeDistance } from "../src/game/world/fields.ts";
import { CELL_DEPTH, CELL_WIDTH, PLATE_DEPTH, PLATE_WIDTH, cellKey, plateAt, platesFor, projectedZ } from "../src/game/world/plates/layout.ts";

test("the projector keeps quarter overlaps and assigns shared edges to one receiver", () => {
  const centre = plateAt(0, 0);
  assert.equal(plateAt(1, 0).x - centre.x, 0.75 * PLATE_WIDTH);
  assert.ok(Math.abs(plateAt(0, 1).z - centre.z - 0.75 * PLATE_DEPTH) < 1e-9);
  assert.equal(cellKey(centre.x + CELL_WIDTH / 2 - 1e-5, centre.z), "0_0");
  assert.equal(cellKey(centre.x + CELL_WIDTH / 2 + 1e-5, centre.z), "1_0");
  assert.ok(projectedZ(centre.z, 3) < centre.z);
});

for (const id of ["district", "backstreet"]) {
  const map: MapData = JSON.parse(readFileSync(new URL(`../../../content/maps/${id}.json`, import.meta.url), "utf8"));
  test(`${id} projections cover the farthest camera corners`, () => {
    const keys = new Set(platesFor(map).map(p => cellKey(p.x, p.z)));
    for (const x of [-44, 0, map.width, map.width + 44]) {
      for (const z of [-28, 0, map.height, map.height + 24]) assert.ok(keys.has(cellKey(x, z)));
    }
  });
  test(`${id} delivered WebP cutouts coincide with surveyed streets to 0.24 metres`, () => {
    const folder = new URL(`../../../art/world/gen/plates/${id}/`, import.meta.url);
    const files = new Set(readdirSync(folder));
    for (const tile of platesFor(map)) {
      for (const suffix of ["", "-low"]) assert.ok(files.has(`${tile.col}_${tile.row}${suffix}.webp`));
    }
    const width = 216, height = Math.round(width * CELL_DEPTH / CELL_WIDTH);
    for (const name of readdirSync(folder)) {
      const match = /^(-?\d+)_(-?\d+)(?:-low)?\.webp$/.exec(name);
      if (!match) continue;
      const tile = plateAt(Number(match[1]), Number(match[2]));
      const alpha = execFileSync("ffmpeg", ["-xerror", "-v", "error", "-threads", "1", "-i", fileURLToPath(new URL(name, folder)),
        "-vf", `format=rgba,alphaextract,scale=${width}:${height}:flags=neighbor`, "-f", "rawvideo", "-pix_fmt", "gray", "pipe:1"]);
      assert.equal(alpha.length, width * height);
      for (let j = 0; j < height; j++) for (let i = 0; i < width; i++) {
        const x = tile.x + ((i + 0.5) / width - 0.5) * CELL_WIDTH;
        const z = tile.z + ((j + 0.5) / height - 0.5) * CELL_DEPTH;
        const d = Math.min(...map.walkable.map(shape => shapeDistance(shape, x, z)));
        if (Math.abs(d) <= 0.24) continue;
        assert.equal(alpha[j * width + i] < 128, d < 0, `${name}: cutout at ${x.toFixed(2)}, ${z.toFixed(2)} is ${d.toFixed(2)} m from the edge`);
      }
    }
  });
}

test("every exchange and camp storefront stands on closed ground", async () => {
  const { planWorld, sampleField } = await import("../src/game/worldPlan.ts");
  const { yardLandmarks, washCourtCounters } = await import("../src/game/world/plates/landmarks.ts");
  const { exchangeFronts } = await import("../src/game/world/plates/exchanges.ts");
  const { curbFurniture } = await import("../src/game/world/plates/curb.ts");
  const { commercialBays } = await import("../src/game/world/plates/commercial.ts");
  const { bayPoint } = await import("../src/game/world/shopPlan.ts");
  const kit: Record<string, KitDims> = JSON.parse(readFileSync(new URL("../../../art/world/world_table.json", import.meta.url), "utf8"));
  delete kit._doc;
  for (const id of ["district", "backstreet"]) {
    const map: MapData = JSON.parse(readFileSync(new URL(`../../../content/maps/${id}.json`, import.meta.url), "utf8"));
    const plan = planWorld(map, { kit });
    const yards = yardLandmarks(map, plan), banks = exchangeFronts(map, plan);
    assert.deepEqual(yards.map(y => y.site).sort(), map.camps.map(c => c.id).sort());
    assert.equal(banks.length, map.bases.length);
    assert.equal(washCourtCounters(map, plan).length, map.camps.filter(c => c.type === "discs").length);
    for (const building of [...yards, ...banks, ...washCourtCounters(map, plan), ...curbFurniture(map, plan), ...commercialBays(map, plan)]) {
      for (let x = -building.width / 2; x <= building.width / 2; x += 0.2) {
        for (let z = -building.depth / 2; z <= building.depth / 2; z += 0.2) {
          const [worldX, worldZ] = bayPoint(building, x, z);
          assert.ok(sampleField(plan.walk, worldX, worldZ) > 0.1, `${id}: ${building.kind} on an open cell`);
        }
      }
    }
  }
});
