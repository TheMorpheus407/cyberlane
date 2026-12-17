// The hunt's block-level evidence: which blocks a played build carries, what a block's row says, and candidates
// made to carry a wanted block.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { BuildSpec } from "@cyberlane/botclient";
import { createPreview, createPrng } from "@cyberlane/sim";
import { loadContent } from "../src/content.ts";
import type { CoverageRecord } from "../src/hunt/blockCoverage.ts";
import { MIN_SCREENED, blockCoverage, blocksOfSpec, formatBlockCoverage, leastCovered } from "../src/hunt/blockCoverage.ts";
import { PRICE_BANDS, openingBuildPrice } from "../src/hunt/seeds.ts";
import { targetedCandidate } from "../src/hunt/targeted.ts";
import type { Evaluation } from "../src/search/evaluate.ts";

const WALL = { id: "w", name: "w", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 18 }] }, do: [{ block: "wld.wall", range: 9, width: 4, seconds: 4, integrity: 0 }] } };

function spec(programs: unknown[]): BuildSpec {
  return { name: "x", idea: "", opening: [{ augment: "weapon" }, ...programs.map((program) => ({ program }))], kit: [], plans: [["weapon"]], dodge: true, uplink: null } as BuildSpec;
}

function evaluation(rate: number, low: number): Evaluation {
  return { rate, interval: { low, high: 1 }, games: 40, wins: rate * 40 } as Evaluation;
}

function record(id: string, programs: unknown[], screen: number, confirm: [number, number] | null = null): CoverageRecord {
  return { id, spec: spec(programs), screen: evaluation(screen, 0), confirm: confirm ? evaluation(confirm[0], confirm[1]) : null };
}

test("hunt blocks: a played build's blocks are those of the Programs it buys, slots included", () => {
  assert.deepEqual(blocksOfSpec(spec([WALL])), ["act.active", "act.charges", "rch.time", "wld.wall"]);
  assert.deepEqual(blocksOfSpec(spec([])), []);
});

test("hunt blocks: a row passes on enough clean builds, fails on a confirmed breach, and says when it is thin or never generated", () => {
  const clean = Array.from({ length: MIN_SCREENED }, (_, i) => record(`c${i}`, [WALL], 0.4 + i * 0.01));
  const rows = (records: CoverageRecord[]) => new Map(blockCoverage(records, ["wld.wall", "wld.enclosure", "rch.time"], 0.65, 0.55).map((r) => [r.block, r]));
  const passed = rows(clean);
  assert.equal(passed.get("wld.wall")?.status, "passed");
  assert.equal(passed.get("wld.wall")?.screened, MIN_SCREENED);
  assert.equal(passed.get("wld.wall")?.bestId, `c${MIN_SCREENED - 1}`);
  assert.equal(passed.get("wld.enclosure")?.status, "not generated");
  assert.equal(rows(clean.slice(0, 3)).get("wld.wall")?.status, "thin");
  // High in screening alone is no breach; a confirmed rate above the ceiling with its lower bound above 55 % is.
  assert.equal(rows([...clean, record("hot", [WALL], 0.9)]).get("wld.wall")?.status, "passed");
  assert.equal(rows([...clean, record("edge", [WALL], 0.9, [0.7, 0.5])]).get("wld.wall")?.status, "passed");
  const failed = rows([...clean, record("breach", [WALL], 0.9, [0.8, 0.7])]);
  assert.equal(failed.get("wld.wall")?.status, "not passed");
  assert.equal(failed.get("rch.time")?.breaches, 1, "every block of the breaching build carries the mark");
  assert.match(formatBlockCoverage([...failed.values()]).join("\n"), /\| `wld\.wall` \| not passed \| 9 \| 1 \| 80\.0% \| `breach` \| 1 \|/);
});

test("hunt blocks: the least-played wanted block is asked for next, and a candidate made for a block carries it inside its band", () => {
  const played = [record("a", [WALL], 0.5)];
  assert.equal(leastCovered(played, ["wld.wall", "wld.enclosure"]), "wld.enclosure");
  assert.equal(leastCovered(played, []), null);
  const content = loadContent("backstreet", "1v1");
  const preview = createPreview(content.balance, content.pricing, content.mode.windowTicks);
  const rng = createPrng(7);
  const band = PRICE_BANDS[PRICE_BANDS.length - 1];
  for (const block of ["wld.enclosure", "mob.portal", "def.projectile_block"]) {
    const made = targetedCandidate(rng, preview, band, block);
    assert.ok(made, `a build with ${block}`);
    assert.ok(blocksOfSpec(made.spec).includes(block), made.origin);
    assert.ok(openingBuildPrice(preview, made.spec) >= 0, `${block}: a legal opening`);
  }
});
