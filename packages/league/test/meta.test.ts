// The parts of the yardstick of balance round 2 that need no match: families, orders, tables and mixtures, and
// the procedure itself on a league that is made up (meta/loop.ts with pools that answer from a hidden strength).
import assert from "node:assert/strict";
import { existsSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { test } from "node:test";
import type { BuildSpec } from "@cyberlane/botclient";
import { BUILDS, UPLINK } from "@cyberlane/botclient";
import type { ProgramDef } from "@cyberlane/sim";
import { createPrng } from "@cyberlane/sim";
import { CONTENT_DIR, loadContent } from "../src/content.ts";
import { familyOf, familyOfSpec, isUplink, openingBuild, programKinds } from "../src/meta/family.ts";
import type { Member } from "../src/meta/loop.ts";
import { commonPurchases, familyAt, familyWeights, formatMeta, metaDefaults, ownedAt, runMeta } from "../src/meta/loop.ts";
import type { LuaPool } from "../src/meta/luaPool.ts";
import { mixtureOf, rateAgainstMixture, ratesOf, resample, tableOf } from "../src/meta/matrix.ts";
import { MAX_CYCLE, MAX_OPENING_AUGMENTS, MIN_CYCLE, emptyTally, mutateOrder, orderKey, repairOrder, spaceOf, weightedRate } from "../src/meta/orders.ts";
import type { Order } from "../src/meta/playstyles.ts";
import { HAND_ORDERS, PLAYSTYLES, loadKits, orderFor, orderProblems, ordersLua, readOrderFile, specOf, withUplink } from "../src/meta/playstyles.ts";
import { mixtureSearchDefaults } from "../src/meta/search.ts";
import type { MatchRecord } from "../src/scriptLeague.ts";
import type { MatchJob, MatchOutcome } from "../src/search/jobs.ts";
import type { Pool } from "../src/search/pool.ts";
import { previewFor } from "../src/search/setup.ts";

// Every Augment of the balance data: the order search may put any of them into a cycle.
const AUGMENTS = Object.keys(loadContent("backstreet", "1v1").balance.augments);

function programOf(build: string, id: string): ProgramDef {
  for (const step of BUILDS[build].opening) if ("program" in step && step.program.id === id) return step.program;
  throw new Error(`no Program ${id} in ${build}`);
}

test("family: a Program's kinds follow from its blocks", () => {
  assert.deepEqual(programKinds(programOf("poke", "needle")), ["skillshot"]);
  assert.deepEqual(programKinds(programOf("burst", "lock")), ["targeted control"]);
  assert.deepEqual(programKinds(programOf("burst", "spike")), ["targeted damage"]);
  assert.deepEqual(programKinds(programOf("onhit", "sting")), ["on-hit"]);
  assert.deepEqual(programKinds(programOf("onhit", "quicken")), ["on-hit"]);
  assert.deepEqual(programKinds(programOf("zone", "mire")), ["zone"], "the circle that places a zone does not make it a skillshot");
  assert.deepEqual(programKinds(programOf("zone", "pulse")), ["skillshot"], "an area around the owner can be left");
  assert.deepEqual(programKinds(programOf("tank", "bulwark")), ["sustain"]);
  assert.deepEqual(programKinds(programOf("tank", "patch")), ["sustain"]);
  assert.ok(programKinds(programOf("assassin", "slip")).includes("mobility"));
  assert.deepEqual(programKinds(UPLINK), []);
  assert.equal(isUplink(UPLINK), true);
  assert.equal(isUplink(programOf("poke", "needle")), false);
  // A shot that damages structures is siege as well; a zone on structures likewise.
  const ram: ProgramDef = { id: "r", root: { block: "act.active", do: [{ block: "del.line", range: 10, width: 1, speed: 20, affects: ["structure"], onHit: [{ block: "dmg.direct", amount: 100 }] }] } };
  assert.deepEqual(programKinds(ram), ["skillshot", "siege"]);
});

test("family: a build's family is where its Program Credits go; Augments alone are their own family", () => {
  const preview = previewFor("backstreet", "1v1");
  assert.equal(familyOfSpec(preview, BUILDS.poke).key, "skillshot");
  assert.equal(familyOfSpec(preview, BUILDS.zone).kinds[0], "zone");
  assert.equal(familyOfSpec(preview, BUILDS.onhit).key, "on-hit");
  assert.equal(familyOfSpec(preview, BUILDS.tank).key, "sustain");
  assert.equal(familyOfSpec(preview, BUILDS.augments).key, "few or no Programs");
  assert.ok(familyOfSpec(preview, BUILDS.burst).kinds.includes("targeted control"));
  // The Uplink alone is no Program build, and a build that is nearly all Augments is none either.
  assert.equal(familyOf(preview, { augments: { weapon: 4, integrity: 4 }, programs: [UPLINK] }).key, "few or no Programs");
  const mostly = familyOf(preview, { augments: { weapon: 12, integrity: 12, plating: 10 }, programs: [programOf("onhit", "sting")] });
  assert.equal(mostly.key, "few or no Programs", `Program share ${mostly.programShare}`);
  // What a build owns at a budget: early it is the first purchases only.
  const early = ownedAt(preview, BUILDS.poke, 700);
  assert.ok(early.price <= 700 && early.programs.length >= 1);
  const late = ownedAt(preview, BUILDS.poke, 6000);
  assert.ok(late.price > 4500 && late.price <= 6000, `the cycle goes on to the budget: ${late.price}`);
  assert.equal(familyAt(preview, BUILDS.poke, 6000).kinds[0], "skillshot");
  const common = commonPurchases(preview, [BUILDS.poke, BUILDS.zone, BUILDS.burst], 6000);
  assert.ok((common.augments.compute ?? 0) >= 1 && (common.augments.integrity ?? 0) >= 1, "all three buy Compute and Integrity");
  assert.deepEqual(commonPurchases(preview, [BUILDS.poke, BUILDS.augments], 6000).kinds, []);
});

test("playstyles: every example script's kit is read from Lua, and its hand-written order is a legal order of it", async () => {
  const kits = await loadKits();
  const preview = previewFor("backstreet", "1v1");
  for (const name of PLAYSTYLES) {
    assert.deepEqual(orderProblems(HAND_ORDERS[name], kits[name], AUGMENTS), [], name);
    const spec = specOf(name, HAND_ORDERS[name], kits[name]);
    assert.ok(preview.price(openingBuild(spec.opening)) >= 0, `${name}: the opening is a legal build`);
    for (const id of Object.keys(kits[name])) assert.ok(preview.validate(kits[name][id]).program !== null, `${name}.${id} compiles`);
  }
  const shipped = readOrderFile();
  for (const [map, mode] of [["backstreet", "1v1"], ["district", "4v4"]] as const) {
    const content = loadContent(map, mode);
    const prices = previewFor(map, mode);
    for (const name of PLAYSTYLES) {
      const order = orderFor(shipped, content.mode.teamSize, name);
      assert.deepEqual(orderProblems(order, kits[name], AUGMENTS), [], `${mode} ${name}`);
      const { opening } = specOf(name, order, kits[name]);
      for (let i = 1; i <= opening.length; i++) {
        const price = prices.price(openingBuild(opening.slice(0, i)));
        assert.ok(price >= 0, `${mode} ${name} has an invalid opening at step ${i}`);
        if (i === 1) assert.ok(price <= content.balance.credits.start, `${mode} ${name} first purchase costs ${price} CR`);
      }
    }
  }
  assert.deepEqual(Object.keys(kits.needle).sort(), ["bodkin", "lance", "needle"]);
  assert.deepEqual(Object.keys(kits.ghost), []);
  // The ported scripts carry the Programs of their TypeScript models.
  const same = (a: ProgramDef, b: ProgramDef): boolean => preview.validate(a).program?.key === preview.validate(b).program?.key;
  assert.ok(same(kits.needle.needle, programOf("poke", "needle")));
  assert.ok(same(kits.mire.mire, programOf("zone", "mire")));
  // An order as a build: the Uplink second, an upgrade as a swap with its moment.
  const spec = specOf("needle", HAND_ORDERS.needle, kits.needle);
  assert.equal("program" in spec.opening[1] && spec.opening[1].program.id, "uplink");
  const swap = spec.opening.find((s) => "replace" in s);
  assert.ok(swap && "replace" in swap && swap.replace === "needle" && swap.program.id === "bodkin" && swap.at === 7000);
  assert.equal(specOf("ghost", HAND_ORDERS.ghost, kits.ghost).uplink, null, "an order of Augments alone buys no Uplink");
  assert.deepEqual(withUplink([{ program: "a" }, { augment: "weapon" }]), [{ program: "a" }, { program: "uplink" }, { augment: "weapon" }]);
});

test("orders: every change gives a legal order of the script's space, and repair is idempotent", async () => {
  const kits = await loadKits();
  const rng = createPrng(5);
  for (const name of PLAYSTYLES) {
    const space = spaceOf(name, AUGMENTS);
    let order: Order = repairOrder(HAND_ORDERS[name], space);
    assert.equal(orderKey(order), orderKey(repairOrder(order, space)));
    const seen = new Set<string>();
    for (let i = 0; i < 300; i++) {
      order = mutateOrder(rng, order, space);
      seen.add(orderKey(order));
      assert.deepEqual(orderProblems(order, kits[name], AUGMENTS), [], `${name} after ${i + 1} changes`);
      const bought = order.opening.filter((s) => !("augment" in s) && !("replace" in s)).map((s) => ("program" in s ? s.program : ""));
      assert.deepEqual(bought.slice().sort(), space.programs.slice().sort(), `${name}: every Program of the kit exactly once`);
      assert.ok(order.opening.filter((s) => "augment" in s).length <= MAX_OPENING_AUGMENTS);
      assert.ok(order.cycle.length >= MIN_CYCLE && order.cycle.length <= MAX_CYCLE);
      assert.equal(orderKey(order), orderKey(repairOrder(order, space)));
    }
    assert.ok(seen.size > 100, `${name}: the changes reach many orders (${seen.size})`);
  }
  // Repair: a Program bought twice, an unknown Augment, an upgrade before its Program, an empty cycle.
  const space = spaceOf("needle", AUGMENTS);
  const fixed = repairOrder({ opening: [{ replace: "needle", program: "bodkin", at: 5000 }, { program: "lance" }, { augment: "nonsense" }, { program: "lance" }], cycle: [] }, space);
  assert.deepEqual(fixed.opening, [{ program: "lance" }, { program: "needle" }, { replace: "needle", program: "bodkin", at: 5000 }]);
  assert.ok(fixed.cycle.length >= MIN_CYCLE);
});

test("orders: the Lua module is made from the order file, and the file in the repository is in step with it", () => {
  const lua = ordersLua({ note: "", madeFor: {}, orders: { "1": { needle: { opening: [{ program: "needle" }, { augment: "compute" }, { replace: "needle", program: "bodkin", at: 7000 }], cycle: ["compute", "integrity"] } } } });
  assert.match(lua, /\["1"\] = \{/);
  assert.match(lua, /needle = \{/);
  assert.match(lua, /\{ program = "needle" \},\n\s+\{ program = "uplink" \},\n\s+\{ augment = "compute" \},\n\s+\{ replace = "needle", program = "bodkin", at = 7000 \}/);
  assert.match(lua, /cycle = \{ "compute", "integrity" \}/);
  const file = join(CONTENT_DIR, "scripts", "orders.json");
  if (existsSync(file)) assert.equal(readFileSync(join(CONTENT_DIR, "scripts", "common", "orders.lua"), "utf8"), ordersLua(readOrderFile()), "run `npm run orders -- --write` or regenerate common/orders.lua");
});

function record(a: string, b: string, seed: number, winner: "A" | "B" | null): MatchRecord {
  return { a, b, seed, map: "backstreet", mode: "1v1", finished: winner !== null, winner, minutes: 12, halts: [], replayIdentical: null, wallSeconds: 1, packSeconds: 0, luaSeconds: 0, scripts: 2, windows: 100, instructionsPeak: 0, instructionsMean: 0, memoryPeakBytes: 0, kills: [0, 0], lastHits: [0, 0], denies: [0, 0], casts: [0, 0] };
}

test("table and mixture: wins by side, halves for matches without a winner, and rates against a mixture", () => {
  const cells = tableOf(["x", "y", "z"], [record("x", "y", 1, "A"), record("y", "x", 1, "A"), record("x", "y", 2, "A"), record("y", "x", 2, null), record("x", "z", 1, "B"), record("q", "x", 1, "A")]);
  assert.deepEqual(cells[0][1], { games: 4, wins: 2.5 });
  assert.deepEqual(cells[1][0], { games: 4, wins: 1.5 });
  assert.deepEqual(cells[0][2], { games: 1, wins: 0 });
  assert.deepEqual(cells[1][2], { games: 0, wins: 0 });
  const rates = ratesOf(cells);
  assert.equal(rates[0][1], 0.625);
  assert.equal(rates[1][2], 0.5, "a pair that never met counts as even");
  assert.equal(rates[2][2], 0.5);
  // A candidate against a mixture: the weighted mean of its rates, opponents without a match left out.
  const r = rateAgainstMixture([{ games: 10, wins: 8 }, { games: 10, wins: 4 }, { games: 0, wins: 0 }], [0.5, 0.25, 0.25]);
  assert.ok(Math.abs(r.rate - (0.8 * 0.5 + 0.4 * 0.25) / 0.75) < 1e-12);
  assert.ok(r.low < r.rate && r.high > r.rate && r.games === 20);
  const sure = rateAgainstMixture([{ games: 1000, wins: 800 }], [1]);
  assert.ok(sure.high - sure.low < 0.06, "more matches, a narrower interval");
  const t = emptyTally(2);
  t.games = [10, 10];
  t.wins = [8, 4];
  assert.ok(Math.abs(weightedRate(t, [2, 1]).rate - (0.8 * 2 + 0.4) / 3) < 1e-12);
});

test("mixture: rock, paper, scissors measured with noise has three carriers; drawing the table again is repeatable", () => {
  const n = 40;
  const cell = (wins: number): { games: number; wins: number } => ({ games: n, wins });
  // Each beats the next 30 of 40; a fourth loses 30 of 40 to all three.
  const cells = [
    [cell(0), cell(30), cell(10), cell(30)],
    [cell(10), cell(0), cell(30), cell(30)],
    [cell(30), cell(10), cell(0), cell(30)],
    [cell(10), cell(10), cell(10), cell(0)],
  ];
  for (let i = 0; i < 4; i++) cells[i][i] = { games: 0, wins: 0 };
  const m = mixtureOf(cells, createPrng(3), 200);
  for (let i = 0; i < 3; i++) assert.ok(Math.abs(m.weights[i] - 1 / 3) < 1e-9);
  assert.ok(m.weights[3] < 1e-9);
  assert.ok(Math.abs(m.against[0] - 0.5) < 1e-9 && m.against[3] < 0.3);
  for (let i = 0; i < 3; i++) {
    assert.ok(m.present[i] > 0.95, `carrier ${i} is in nearly every table drawn again: ${m.present[i]}`);
    assert.ok(m.low[i] > 0.15 && m.high[i] < 0.55, `its weight stays near a third: ${m.low[i]} to ${m.high[i]}`);
  }
  assert.ok(m.present[3] < 0.02);
  assert.ok(m.bestAgainst.median >= 0.5 && m.bestAgainst.high < 0.62, "on tables drawn again the measured mixture is beaten by little");
  const again = mixtureOf(cells, createPrng(3), 200);
  assert.deepEqual(again.mean, m.mean, "seeded: the same numbers again");
  const a = resample(cells, createPrng(9));
  for (let i = 0; i < 4; i++) for (let j = 0; j < 4; j++) if (i !== j) assert.equal(a[i][j].wins + a[j][i].wins, n);
});

// ---- the procedure on a league that is made up -------------------------------------------------------------

/** A deterministic coin for a pairing: a hash of the names and the seed in [0, 1). */
function coin(a: string, b: string, seed: number): number {
  let h = 2166136261;
  for (const ch of `${a}|${b}|${seed}`) h = Math.imul(h ^ ch.charCodeAt(0), 16777619);
  return ((h >>> 0) % 100000) / 100000;
}

test("procedure: on a made-up league the search's build joins the population and the next pass ends the run", async () => {
  const preview = previewFor("backstreet", "1v1");
  // Hidden strengths: the scripts differ a little; a build with a zone Program is far stronger than anything
  // in the starting population, and nothing is stronger than that.
  const strengthOf = (build: BuildSpec | undefined, name: string): number => {
    if (name.startsWith("lua:bot-") || name.startsWith("field-")) {
      const script = name.replace("lua:bot-", "").replace("field-", "");
      if (script.startsWith("find")) return 3;
      return PLAYSTYLES.indexOf(script) * 0.1;
    }
    if (!build) return 0;
    const zone = build.opening.some((s) => "program" in s && JSON.stringify(s.program).includes("wld.zone"));
    return zone ? 3 : -1;
  };
  const p = (sa: number, sb: number): number => 1 / (1 + Math.exp(sb - sa));
  let luaPlayed = 0;
  const lua: LuaPool = {
    processes: 0,
    stats: { played: 0, fromJournal: 0, cpuSeconds: 0, gameMinutes: 0 },
    async run(jobs, book) {
      luaPlayed += jobs.length;
      return jobs.map((j) => {
        const s = (type: string): number => (type.startsWith("gen:") ? strengthOf(book[type.slice(4)], type) : strengthOf(undefined, type));
        return record(j.a, j.b, j.seed, coin(j.a, j.b, j.seed) < p(s(j.a), s(j.b)) ? "A" : "B");
      });
    },
    async close() {},
  };
  const ts: Pool = {
    workers: 0,
    stats: { played: 0, fromJournal: 0, cpuSeconds: 0, gameMinutes: 0 },
    async run(jobs: MatchJob[]): Promise<MatchOutcome[]> {
      return jobs.map((j) => {
        const side = { price: [], kills: 0, deaths: 0, casts: 0, lastHits: 0, earned: 0, finalPrice: 0 };
        const win = coin(j.a.name, j.b.name, j.seed) < p(strengthOf(j.a.build, j.a.name), strengthOf(j.b.build, j.b.name));
        return { winner: win ? "A" : "B", minutes: 10, a: side, b: side, wallSeconds: 0 };
      });
    },
    async close() {},
  };
  const kits = await loadKits();
  const members: Member[] = PLAYSTYLES.map((name) => {
    const build = specOf(name, HAND_ORDERS[name], kits[name]);
    return { name, type: "lua:bot-" + name, build, origin: "example script", family: familyAt(preview, build, 4500) };
  });
  const search = mixtureSearchDefaults("backstreet", "1v1");
  search.generations = 2;
  search.population = 24;
  search.finalists = 6;
  const o = metaDefaults("backstreet", "1v1", search);
  o.passes = 3;
  o.seeds = [1, 2, 3, 4, 5, 6];
  o.bootstrapRounds = 50;
  const lines: string[] = [];
  const result = await runMeta(lua, ts, preview, members, o, (l) => lines.push(l));
  assert.ok(result.passes.length >= 2 && result.passes.length <= 3);
  const first = result.passes[0];
  assert.equal(first.members.length, 11);
  assert.ok(Math.abs(first.mixture.weights.reduce((a, b) => a + b, 0) - 1) < 1e-9);
  assert.equal(first.joined, "find-1", first.verdict);
  assert.ok(first.confirmations[0].verified !== undefined, "the leader of the confirmation played fresh seeds");
  assert.ok(first.confirmations[0].verified.rate > 0.8, "a build with the hidden strength beats the first mixture");
  // In the second pass the find is a member, carries the mixture, and nothing beats it clearly.
  const second = result.passes[1];
  assert.equal(second.members.length, 12);
  assert.equal(second.members[11].type, "gen:find-1");
  assert.ok(second.mixture.weights[11] > 0.9, `the strongest member carries the mixture: ${second.mixture.weights[11]}`);
  const last = result.passes[result.passes.length - 1];
  assert.equal(last.joined, null);
  assert.ok((last.confirmations[0].verified ?? last.confirmations[0]).rate < 0.62, last.verdict);
  assert.ok(result.book["find-1"] !== undefined);
  assert.equal(familyWeights(result.members, last.mixture.weights)[0].weight > 0.9, true);
  const text = formatMeta(result);
  assert.match(text, /Pass 1: 11 members/);
  assert.match(text, /find-1/);
  assert.match(text, /highest rate of a build the search found against the final mixture/);
  assert.ok(luaPlayed > 0 && lines.some((l) => l.includes("mixture")));
});
