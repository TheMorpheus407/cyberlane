// Coefficients set together (meta/fit.ts), on a league that is made up: the panel's results follow from two
// hidden "right" values, and the coordinate search has to find them from where it starts, stay inside its span,
// and leave alone a coefficient the panel says nothing about.
import assert from "node:assert/strict";
import { test } from "node:test";
import { BUILDS } from "@cyberlane/botclient";
import type { FitOptions, PanelMember } from "../src/meta/fit.ts";
import { evaluatePanel, fitCoefficients, formatFit, tidy } from "../src/meta/fit.ts";
import type { MatchJob, MatchOutcome } from "../src/search/jobs.ts";
import type { Pool } from "../src/search/pool.ts";
import type { LuaPool } from "../src/meta/luaPool.ts";
import type { MatchRecord } from "../src/scriptLeague.ts";

function coin(text: string): number {
  let h = 2166136261;
  for (const ch of text) h = Math.imul(h ^ ch.charCodeAt(0), 16777619);
  return ((h >>> 0) % 100000) / 100000;
}

/**
 * A league in which "poke" is too strong while `alpha` is below 400 and "zone" is too weak while `beta` is above
 * 2: each member's strength is the logarithm of the distance of its coefficient from the right value. `gamma`
 * changes nothing.
 */
function madeUpPool(): Pool & { played: number } {
  const strength = (name: string, c: Record<string, number>): number => {
    if (name === "poke") return 1.5 * Math.log(400 / c.alpha);
    if (name === "zone") return -1.5 * Math.log(c.beta / 2);
    return 0;
  };
  const pool = {
    workers: 0,
    played: 0,
    stats: { played: 0, fromJournal: 0, cpuSeconds: 0, gameMinutes: 0 },
    async run(jobs: MatchJob[]): Promise<MatchOutcome[]> {
      pool.played += jobs.length;
      return jobs.map((j) => {
        const c = j.coefficients as Record<string, number>;
        const p = 1 / (1 + Math.exp(strength(j.b.name, c) - strength(j.a.name, c)));
        const side = { price: [], kills: 0, deaths: 0, casts: 0, lastHits: 0, earned: 0, finalPrice: 0 };
        // The coin depends on the pairing and the seed only: two vectors are compared on the same matches.
        return { winner: coin(`${j.a.name}|${j.b.name}|${j.seed}`) < p ? "A" : "B", minutes: 10, a: side, b: side, wallSeconds: 0 };
      });
    },
    async close(): Promise<void> {},
  };
  return pool;
}

const PANEL: PanelMember[] = ["poke", "zone", "tank", "onhit", "augments", "dodger"].map((name) => ({ name, build: BUILDS[name], weight: 1 }));

function options(start: Record<string, number>): FitOptions {
  return { map: "backstreet", mode: "1v1", seeds: Array.from({ length: 30 }, (_, i) => i + 1), maxMinutes: 40, start, span: 8, step: 2, sweeps: 4, anchor: 0.0005 };
}

test("tidy: three significant digits", () => {
  assert.equal(tidy(1600), 1600);
  assert.equal(tidy(1131.37), 1130);
  assert.equal(tidy(0.212132), 0.212);
  assert.equal(tidy(42.4264), 42.4);
  assert.equal(tidy(0), 0);
});

test("panel: rates against the rest, the spread from one half, and the charge for leaving the start", async () => {
  const pool = madeUpPool();
  const o = options({ alpha: 100, beta: 8, gamma: 5 });
  const at = await evaluatePanel(pool, PANEL, { alpha: 100, beta: 8, gamma: 5 }, o);
  assert.equal(at.matches, 15 * 30 * 2);
  assert.ok(at.rates[0] > 0.8, `poke is too strong at the start: ${at.rates[0]}`);
  assert.ok(at.rates[1] < 0.2, `zone is too weak at the start: ${at.rates[1]}`);
  assert.ok(Math.abs(at.score - at.spread) < 1e-12, "at the starting values nothing is charged");
  const moved = await evaluatePanel(pool, PANEL, { alpha: 400, beta: 2, gamma: 5 }, o);
  assert.ok(moved.spread < at.spread / 4, "at the right values the panel is level");
  assert.ok(moved.score > moved.spread, "and the distance from the start is charged");
});

test("fit: finds both hidden values together, leaves the idle coefficient alone, and stays inside its span", async () => {
  const pool = madeUpPool();
  const o = options({ alpha: 100, beta: 8, gamma: 5 });
  const steps: string[] = [];
  const r = await fitCoefficients(pool, PANEL, o, (t) => steps.push(t.coefficient));
  assert.ok(r.best.values.alpha >= 280 && r.best.values.alpha <= 570, `alpha near 400: ${r.best.values.alpha}`);
  assert.ok(r.best.values.beta >= 1.4 && r.best.values.beta <= 2.9, `beta near 2: ${r.best.values.beta}`);
  assert.equal(r.best.values.gamma, 5, "a coefficient that changes no match is not moved: moving it only costs");
  assert.ok(r.best.spread < r.start.spread / 4);
  assert.equal(steps.length, 4 * 3);
  assert.equal(r.trace.length, 12);
  for (const t of r.trace) for (const x of t.tried) assert.ok(x.value >= o.start[t.coefficient] / o.span - 1e-9 && x.value <= o.start[t.coefficient] * o.span + 1e-9);
  // The same run again plays nothing new in a pool with a memory, and gives the same answer.
  const again = await fitCoefficients(madeUpPool(), PANEL, o);
  assert.deepEqual(again.best.values, r.best.values);
  const text = formatFit(r, PANEL);
  assert.match(text, /alpha\s+100\s+\d+/);
  assert.match(text, /Trace/);
  // A span of one factor of two cannot reach a value four times away.
  const tight = await fitCoefficients(madeUpPool(), PANEL, { ...o, span: 2 });
  assert.ok(tight.best.values.alpha <= 200 && tight.best.values.beta >= 4);
});

test("fit in script play: every vector reaches its matches through the environment, and the environment is put back", async () => {
  const { evaluatePanelInScriptPlay } = await import("../src/meta/fit.ts");
  const seen: string[] = [];
  let closed = 0;
  // A script league that is made up: "lua:bot-needle" is too strong while alpha is below 400.
  const open = (): LuaPool => ({
    processes: 0,
    stats: { played: 0, fromJournal: 0, cpuSeconds: 0, gameMinutes: 0 },
    async run(jobs) {
      const c = JSON.parse(process.env.CYBERLANE_PRICING ?? "{}") as Record<string, number>;
      seen.push(process.env.CYBERLANE_PRICING ?? "");
      const strength = (type: string): number => (type === "lua:bot-needle" ? 1.5 * Math.log(400 / c.alpha) : 0);
      return jobs.map((j) => {
        const p = 1 / (1 + Math.exp(strength(j.b) - strength(j.a)));
        return { a: j.a, b: j.b, seed: j.seed, map: j.map, mode: j.mode, finished: true, winner: coin(`${j.a}|${j.b}|${j.seed}`) < p ? "A" : "B", minutes: 12, halts: [], replayIdentical: null, wallSeconds: 0, packSeconds: 0, luaSeconds: 0, scripts: 2, windows: 0, instructionsPeak: 0, instructionsMean: 0, memoryPeakBytes: 0, kills: [0, 0], lastHits: [0, 0], denies: [0, 0], casts: [0, 0] } as MatchRecord;
      });
    },
    async close() {
      closed++;
    },
  });
  const members = ["needle", "mire", "ghost", "ram"].map((name) => ({ name, type: "lua:bot-" + name, weight: 1 }));
  const o = options({ alpha: 100, beta: 3 });
  process.env.CYBERLANE_PRICING = '{"kept":1}';
  const start = await evaluatePanelInScriptPlay(open, members, {}, { alpha: 100, beta: 3 }, o);
  const right = await evaluatePanelInScriptPlay(open, members, {}, { beta: 3, alpha: 400 }, o);
  assert.equal(process.env.CYBERLANE_PRICING, '{"kept":1}', "the caller's patch is back in place");
  delete process.env.CYBERLANE_PRICING;
  assert.deepEqual(seen, ['{"alpha":100,"beta":3}', '{"alpha":400,"beta":3}'], "every coefficient of the run is in the patch, in a fixed order");
  assert.equal(closed, 2, "a pool per vector, closed after it");
  assert.equal(start.matches, 6 * 30 * 2);
  assert.ok(start.rates[0] > 0.8 && right.rates[0] > 0.35 && right.rates[0] < 0.65, `needle ${start.rates[0]} then ${right.rates[0]}`);
  assert.ok(right.spread < start.spread / 4);
  // The coordinate search with that evaluation in place of the TypeScript league.
  const r = await fitCoefficients(null, members.map((m) => ({ name: m.name, build: BUILDS.poke, weight: 1 })), o, undefined, (values) => evaluatePanelInScriptPlay(open, members, {}, values, o));
  assert.ok(r.best.values.alpha >= 280 && r.best.values.alpha <= 570, `alpha near 400: ${r.best.values.alpha}`);
  assert.equal(r.best.values.beta, 3);
  assert.equal(process.env.CYBERLANE_PRICING, undefined);
});
