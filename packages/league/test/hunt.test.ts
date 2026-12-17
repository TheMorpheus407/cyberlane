// Fast unit verification of the standing adversarial exploit hunt modules across all 5 objectives.
import assert from "node:assert/strict";
import { test } from "node:test";
import { createPreview } from "@cyberlane/sim";
import { loadContent } from "../src/content.ts";
import { runCombatHunt } from "../src/hunt/combatSearch.ts";
import { formatHuntMarkdown } from "../src/hunt/report.ts";
import { huntRefundAndLock, huntTickCost, huntUptime } from "../src/hunt/runtimeProbes.ts";
import { adversarialSeeds } from "../src/hunt/seeds.ts";
import { createPool } from "../src/search/pool.ts";

test("hunt seeds: all red-team archetypes validate and price cleanly", () => {
  const c = loadContent("backstreet", "1v1");
  const preview = createPreview(c.balance, c.pricing, c.mode.windowTicks);
  const seeds = adversarialSeeds(preview);
  assert.ok(seeds.length >= 12, `expected >= 12 valid red-team seeds, got ${seeds.length}`);
  for (const s of seeds) assert.ok(s.openingPrice > 0, `seed ${s.id} should have positive price`);
});

test("hunt objectives (c, d, e): uptime ceilings, refund/lock fuzz, and 8-Operative tick cost pass cleanly", () => {
  const uptime = huntUptime(42, 4);
  assert.equal(uptime.length, 6, "all 6 protected uptime buckets probed");
  for (const u of uptime) {
    assert.equal(u.breached, false, `uptime breach on ${u.bucket}: ${u.breachDetail}`);
  }

  const refund = huntRefundAndLock(42, 20);
  assert.equal(refund.breached, false, `refund/lock breach: ${refund.breachDetails.join("; ")}`);
  assert.equal(refund.lockBypasses, 0);
  assert.equal(refund.maxCreditExcess, 0);
  assert.ok(refund.maxRefundToCostRatio <= 1.00001);

  const tickCost = huntTickCost(42, 3, 25);
  assert.equal(tickCost.breached, false, `tick cost breach: max=${tickCost.maxTickMs.toFixed(2)}ms`);
  assert.ok(tickCost.peakEntities < 400);
});

test("hunt objectives (a, b) & markdown formatter: runs combat hunt smoke generation cleanly", async () => {
  const c = loadContent("backstreet", "1v1");
  const preview = createPreview(c.balance, c.pricing, c.mode.windowTicks);
  const pool = createPool({ workers: 2 });
  try {
    const combat = await runCombatHunt(pool, preview, {
      seed: 99,
      deadlineMs: Date.now() + 30_000,
      maxGenerations: 1,
      population: 2,
      winRateCeiling: 0.65,
      confirmLowerBound: 0.55,
      screenRounds: 1,
      confirmRounds: 0,
      map: "backstreet",
      mode: "1v1",
      maxMinutes: 20,
      refNames: ["poke", "tank"],
    });
    assert.equal(combat.generations, 1);
    assert.equal(combat.bands.length, 4);
    assert.ok(combat.matchesPlayed >= 8);
    const md = formatHuntMarkdown({
      runId: "smoke",
      commit: "test",
      startedAt: new Date().toISOString(),
      finishedAt: new Date().toISOString(),
      elapsedSeconds: 1,
      workers: 2,
      seed: 99,
      winRateCeiling: 0.65,
      confirmLowerBound: 0.55,
      combat,
      uptime: [],
      refund: { sequences: 1, maxRefundToCostRatio: 1, maxCreditExcess: 0, lockBypasses: 0, breached: false, breachDetails: [] },
      tickCost: { buildsTested: 1, maxTickMs: 1, meanTickMs: 0.5, peakEntities: 20, worstBuildDesc: "x", worstBuildPrice: 500, worstMsPerCredit: 0.001, ceilingTickMs: 15, breached: false },
      clean: true,
    });
    assert.ok(md.includes("Exploit Hunt Report"));
  } finally {
    await pool.close();
  }
});
