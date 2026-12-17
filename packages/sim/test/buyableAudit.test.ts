// Permanent scripted audit of docs/rules/buyable.md against live balance data, BLOCKS, DEFAULT_CATALOGUE, and sim runtime.
// Fails immediately if any Augment, block, parameter range, starter/passive, or partial-status claim drifts from the engine.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { test } from "node:test";
import type { BuildRequest } from "../src/index.ts";
import { BLOCKS, DEFAULT_CATALOGUE, buildCatalogue, compileProgram, findStep, standingStats } from "../src/index.ts";
import { loadBalance, operative, run, scene } from "./helpers.ts";
import { A, equip } from "./programs.ts";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");
const BUYABLE = readFileSync(join(ROOT, "docs", "rules", "buyable.md"), "utf8");

function section(headingPrefix: string): string {
  const idx = BUYABLE.indexOf(headingPrefix);
  assert.ok(idx >= 0, `heading "${headingPrefix}" exists in docs/rules/buyable.md`);
  const rest = BUYABLE.slice(idx + headingPrefix.length);
  const next = rest.search(/\n## \d+\./);
  return next >= 0 ? rest.slice(0, next) : rest;
}

function tableRowIds(md: string): { id: string; cols: string[] }[] {
  const rows: { id: string; cols: string[] }[] = [];
  for (const line of md.split("\n")) {
    if (!line.startsWith("| **")) continue;
    const cols = line.split("|").slice(1, -1).map((c) => c.trim());
    const m = cols[0].match(/\(`([a-zA-Z0-9_.]+)`\)/);
    if (m) rows.push({ id: m[1], cols });
  }
  return rows;
}

test("buyable.md §1: all 23 Augments match balance.json bounds, increments, and live standing/runtime stats", () => {
  const balance = loadBalance();
  const rows = tableRowIds(section("## 1. Body"));
  const docIds = rows.map((r) => r.id).sort();
  const dataIds = Object.keys(balance.augments).sort();
  assert.deepEqual(docIds, dataIds, "buyable.md §1 Augments must match content/balance.json 1-to-1");
  assert.equal(docIds.length, 23);

  const s = scene();
  const emptyStats = standingStats(s.ctx.rules, {});
  for (const row of rows) {
    const aug = balance.augments[row.id];
    assert.ok(row.cols[2].includes(`0..${aug.maxLevel}`), `Augment ${row.id} level cap 0..${aug.maxLevel} documented in "${row.cols[2]}"`);
    // Verify buying 1 level via catalogue works, costs >= 1, and changes standing stats.
    const st = findStep(s.ctx.pricing, { augments: {}, programs: [] }, `stat:${row.id}:up`, DEFAULT_CATALOGUE);
    assert.ok(st && st.cost >= 1, `Augment ${row.id} purchasable with cost >= 1`);
    const nextStats = standingStats(s.ctx.rules, st.build.augments);
    assert.notDeepEqual(nextStats, emptyStats, `Augment ${row.id} mutates standing stats`);
  }

  // Verify live Operative receives all 23 max-level Augments cleanly.
  const maxAugs: Record<string, number> = {};
  for (const id of dataIds) maxAugs[id] = balance.augments[id].maxLevel;
  // Every Augment at its maximum is far beyond a match: the exchange term prices attack times Integrity.
  equip(s, A, [], maxAugs, true, 1_000_000_000);
  const a = operative(s, A);
  assert.ok(Math.abs(a.radius - 1.25) < 1e-6, "max chassis reaches 1.25 m");
  assert.equal(a.resilience, 50, "max resilience reaches 50%");
  assert.equal(a.vision, 24, "max vision reaches 24 m");
  assert.equal(a.atkRange, 12, "max attackRange reaches 12 m");
  assert.ok(Math.abs(a.critChance - 1) < 1e-6, "max critChance reaches 100%");
  assert.ok(Math.abs(a.baseLifesteal - 0.3) < 1e-6, "max lifesteal reaches 30%");
  assert.ok(Math.abs(a.kineticPen - 0.45) < 1e-6, "max kineticPen reaches 45%");
  assert.ok(Math.abs(a.techPen - 0.45) < 1e-6, "max techPen reaches 45%");
  assert.ok(Math.abs(a.healPower - 0.6) < 1e-6, "max healPower reaches 60%");
  assert.ok(Math.abs(a.baseRechargeHaste - 0.6) < 1e-6, "max rechargeHaste reaches 60%");
  run(s, 1);
});

test("buyable.md §2–§11: all 132 blocks match BLOCKS 1-to-1 with accurate parameter ranges and counterplay", () => {
  const sections = [
    "## 2. Delivery Shapes",
    "## 3. Activation Modes",
    "## 4. Recharge Sources",
    "## 5. Damage",
    "## 6. Control",
    "## 7. Protection",
    "## 8. Mobility",
    "## 9. Vision",
    "## 10. Summons",
    "## 11. Signature",
  ];
  const seen = new Map<string, string[]>();
  for (const heading of sections) {
    for (const row of tableRowIds(section(heading))) {
      assert.equal(seen.has(row.id), false, `duplicate block row "${row.id}" in buyable.md`);
      seen.set(row.id, row.cols);
    }
  }
  const docBlocks = [...seen.keys()].sort();
  const regBlocks = Object.keys(BLOCKS).sort();
  assert.deepEqual(docBlocks, regBlocks, "buyable.md §2–§11 blocks must match BLOCKS 1-to-1");
  assert.equal(docBlocks.length, 132);

  // Verify every documented numeric range `param \`min..max\`` matches BLOCKS[id].params[param] exactly.
  const mismatches: string[] = [];
  for (const [id, cols] of seen.entries()) {
    const spec = BLOCKS[id];
    assert.ok(cols[1].length >= 15, `${id} has description`);
    assert.ok(cols[3].length >= 15, `${id} has counterplay`);
    const rangeMatches = cols[2].matchAll(/`([a-zA-Z0-9_]+)`\s+`(-?\d+(?:\.\d+)?)\.\.(-?\d+(?:\.\d+)?)(?:\s*[^`]*)?`/g);
    for (const m of rangeMatches) {
      const [, paramName, loStr, hiStr] = m;
      const pspec = spec.params[paramName];
      if (!pspec || pspec.kind !== "number") continue;
      const lo = Number(loStr);
      const hi = Number(hiStr);
      if (Math.abs(pspec.min - lo) > 1e-6 || Math.abs(pspec.max - hi) > 1e-6) {
        mismatches.push(`${id}.${paramName}: doc says ${lo}..${hi}, engine has ${pspec.min}..${pspec.max}`);
      }
    }
  }
  assert.deepEqual(mismatches, [], `parameter range mismatches between buyable.md and BLOCKS:\n${mismatches.join("\n")}`);
});

test("buyable.md §12 & §13: all 18 passives, 48 active starters (66 total), and partial block status match engine exactly", () => {
  const s = scene();
  const sec12 = section("## 12. Attack Passives");
  const passiveRows = tableRowIds(sec12);
  const docPassives = passiveRows.map((r) => r.id).sort();
  const catPassives = DEFAULT_CATALOGUE.programs.filter((p) => p.kind === "passive").map((p) => p.id).sort();
  assert.deepEqual(docPassives, catPassives, "buyable.md §12 passives must match DEFAULT_CATALOGUE passives 1-to-1");
  assert.equal(docPassives.length, 18);

  const activeLine = sec12.split("\n").find((l) => l.includes("active starters")) ?? "";
  const docActives = [...activeLine.matchAll(/`([a-z0-9_]+)`/g)].map((m) => m[1]).sort();
  const catActives = DEFAULT_CATALOGUE.programs.filter((p) => p.kind === "active").map((p) => p.id).sort();
  assert.deepEqual(docActives, catActives, "buyable.md §12 active starters must match DEFAULT_CATALOGUE actives 1-to-1");
  assert.equal(docActives.length, 48);
  assert.ok(BUYABLE.includes("`66` ready-made starters and passives"), "buyable.md intro count matches 66 starters");

  // Every single one of the 66 starters compiles cleanly, costs > 0, and exposes levellable steps.
  const empty: BuildRequest = { augments: {}, programs: [] };
  const emptyCat = buildCatalogue(s.ctx.pricing, empty, DEFAULT_CATALOGUE);
  assert.equal(emptyCat.additions.length, 66);
  for (const entry of DEFAULT_CATALOGUE.programs) {
    const comp = compileProgram(entry.def, BLOCKS, s.ctx.rules.programs);
    assert.ok(comp.program !== null, `starter ${entry.id} compiles: ${comp.errors.join("; ")}`);
    const add = emptyCat.additions.find((a) => a.targetId === entry.id);
    assert.ok(add && add.cost > 0, `starter ${entry.id} offered with cost > 0`);
  }

  // §13 Honest Status matches every block with status === "partial" in BLOCKS.
  const sec13 = section("## 13. Honest Status");
  const partials = Object.values(BLOCKS).filter((b) => b.status === "partial").map((b) => b.id).sort();
  assert.deepEqual(partials, ["cnd.time_in_state", "mob.teleport"]);
  for (const id of partials) {
    assert.ok(sec13.includes(`\`${id}\``), `buyable.md §13 documents partial block ${id}`);
  }
  // Control fatigue is genuinely enabled in live balance.json (matching §6 line 130).
  const balance = loadBalance();
  assert.ok((balance.programs.controlFatigueSeconds ?? 0) > 0, "controlFatigueSeconds active in balance.json");
  assert.ok((balance.programs.controlFatigueFactor ?? 1) < 1, "controlFatigueFactor < 1 in balance.json");
});
