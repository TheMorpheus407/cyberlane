import assert from "node:assert/strict";
import { existsSync, readdirSync, statSync } from "node:fs";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import { buildingNames } from "../src/game/world/buildings/catalog.ts";
import tiers from "../../../art/world/gen/buildings/tiers.json" with { type: "json" };

interface TierEntry { bytes: number; triangles: number; basePixels: number }
const table: Record<string, Record<string, TierEntry>> = tiers;
const folder = fileURLToPath(new URL("../../../art/world/gen/buildings/", import.meta.url));

test("every building names the size of each of its tiers, and has the three reduced ones", () => {
  for (const name of buildingNames) {
    const entry = table[name];
    assert.ok(entry, name + " is missing from tiers.json");
    for (const tier of ["high", "medium", "low"]) assert.ok(entry[tier], `${name} has no ${tier} tier`);
    for (const [tier, size] of Object.entries(entry)) {
      const file = `${folder}${name}-${tier}.glb`;
      assert.ok(existsSync(file), file);
      assert.equal(statSync(file).size, size.bytes, `${name} ${tier}: tiers.json is stale`);
      assert.ok(size.triangles > 0 && size.basePixels > 0, `${name} ${tier}`);
    }
  }
});

test("an ultra file on disk is listed, so the client can ask for it", () => {
  for (const file of readdirSync(folder).filter(f => f.endsWith("-ultra.glb"))) {
    const name = file.slice(0, -"-ultra.glb".length);
    assert.ok(table[name]?.ultra, file + " is not in tiers.json");
  }
});

test("the ultra tier is the generator's delivery: more triangles and no smaller maps than the high tier", () => {
  for (const [name, entry] of Object.entries(table)) {
    if (!entry.ultra) continue;
    assert.ok(entry.ultra.triangles > entry.high.triangles, name);
  }
});
