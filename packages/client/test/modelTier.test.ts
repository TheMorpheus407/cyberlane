import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { existsSync, readFileSync, readdirSync } from "node:fs";
import { test } from "node:test";
import { MODEL_TIERS, modelTier, nearestTier, tieredFiles, tierOfFile, type ModelTier } from "../src/game/world/modelTier.ts";
import { propFiles } from "../src/game/world/propFiles.ts";

const gen = new URL("../../../art/world/gen/", import.meta.url);

test("the top setting draws the generator's delivery, the others their own tier", () => {
  assert.equal(modelTier("high"), "ultra");
  assert.equal(modelTier("medium"), "medium");
  assert.equal(modelTier("low"), "low");
});

test("a file name carries its tier at the end, also when the part's name has hyphens", () => {
  assert.deepEqual(tierOfFile("street_bike-ultra"), { part: "street_bike", tier: "ultra" });
  assert.deepEqual(tierOfFile("planter-rain-low"), { part: "planter-rain", tier: "low" });
  assert.deepEqual(tierOfFile("wall_4m"), { part: "wall_4m", tier: null });
});

test("a missing tier falls to the next lower one, and only without one to a higher", () => {
  const has = (...tiers: ModelTier[]) => new Set(tiers);
  assert.equal(nearestTier(has("low", "high", "ultra"), "medium"), "low");
  assert.equal(nearestTier(has("high", "ultra"), "low"), "high");
  assert.equal(nearestTier(has("low", "medium", "high"), "ultra"), "high");
  assert.equal(nearestTier(has(), "ultra"), null);
});

test("one file per part: its tier where it has tiers, the untiered file otherwise", () => {
  const files = { "wall_4m": "a", "lamp-ultra": "b", "lamp-low": "c", "lamp": "old", "bench-high": "d" };
  assert.deepEqual(tieredFiles(files, "ultra"), { wall_4m: "a", lamp: "b", bench: "d" });
  assert.deepEqual(tieredFiles(files, "medium"), { wall_4m: "a", lamp: "c", bench: "d" });
});

test("a prop streams from its coarsest file up to the tier of the setting", () => {
  assert.deepEqual(propFiles("bench", "low"), ["bench-low.glb"]);
  assert.deepEqual(propFiles("bench", "high"), ["bench-low.glb", "bench-medium.glb", "bench-high.glb", "bench-ultra.glb"]);
});

interface Size { bytes: number; triangles: number; basePixels: number }

for (const directory of ["streetkit", "furniture", "fixtures"]) {
  test(directory + ": every delivered object has all four tiers, with the sizes its table names", () => {
    const table: Record<string, Record<ModelTier, Size>> = JSON.parse(readFileSync(new URL(directory + "/tiers.json", gen), "utf8"));
    const records = readFileSync(new URL(directory + "/provenance-tiers.jsonl", gen), "utf8").trim().split("\n")
      .map(line => JSON.parse(line) as { file: string; sha256: string });
    const tiered = new Set(readdirSync(new URL(directory, gen)).filter(f => f.endsWith(".glb"))
      .map(f => tierOfFile(f.slice(0, -4))).filter(f => f.tier).map(f => f.part));
    assert.deepEqual([...tiered].sort(), Object.keys(table).sort());
    for (const [part, tiers] of Object.entries(table)) {
      assert.deepEqual(Object.keys(tiers).sort(), [...MODEL_TIERS].sort(), part);
      // No tier is heavier than the one above it (a shrub whose leaves cannot be collapsed keeps its mesh), and ultra
      // is the full delivery.
      assert.ok(tiers.ultra.triangles > 150000, part + " ultra is the full mesh");
      assert.ok(tiers.ultra.basePixels >= 2048, part + " ultra keeps the delivered maps");
      for (let i = 1; i < MODEL_TIERS.length; i++) {
        assert.ok(tiers[MODEL_TIERS[i - 1]].triangles <= tiers[MODEL_TIERS[i]].triangles, part + " " + MODEL_TIERS[i]);
      }
      for (const tier of MODEL_TIERS) {
        const file = new URL(`${directory}/${part}-${tier}.glb`, gen);
        assert.ok(existsSync(file), part + " " + tier);
        const bytes = readFileSync(file);
        assert.equal(bytes.length, tiers[tier].bytes, part + " " + tier);
        const record = records.find(r => r.file === `art/world/gen/${directory}/${part}-${tier}.glb`);
        assert.equal(record?.sha256, createHash("sha256").update(bytes).digest("hex"), part + " " + tier + " record");
      }
    }
  });
}
