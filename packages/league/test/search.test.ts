// The league's search: the generator makes legal builds and is reproducible, mutation and crossover keep builds
// legal, the statistics are right, the pool remembers matches in its journal, an evaluation stops early for
// clear cases, and the report names the price terms of a build.
import assert from "node:assert/strict";
import { existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { test } from "node:test";
import { BUILDS } from "@cyberlane/botclient";
import { createPrng } from "@cyberlane/sim";
import { CONTENT_DIR } from "../src/content.ts";
import { evaluateMany } from "../src/search/evaluate.ts";
import { augmentGenome, blocksOf, buildAt, crossover, describeGenome, fromBuildSpec, genomeKey, isLegal, mutate, programsOf, randomLegalGenome, randomProgram, toBuildSpec } from "../src/search/genome.ts";
import type { MatchJob } from "../src/search/jobs.ts";
import { jobKey, runJob } from "../src/search/jobs.ts";
import { MAX_WORKERS, createPool, workerCount } from "../src/search/pool.ts";
import type { Entry } from "../src/search/report.ts";
import { analyseEntries, formatReport, termShares } from "../src/search/report.ts";
import { referenceGroup, teamOf } from "../src/search/search.ts";
import { previewFor } from "../src/search/setup.ts";
import { fitPriceSlope, quantile, ridge, wilson } from "../src/search/stats.ts";

const preview = previewFor("backstreet", "1v1");
const TMP = join(CONTENT_DIR, "..", "tmp", "league-test");

test("search: random Programs are legal, cover the block axes, and the generator is reproducible", () => {
  const rng = createPrng(11);
  const blocks = new Set<string>();
  for (let i = 0; i < 400; i++) {
    const def = randomProgram(rng, "p1");
    const r = preview.validate(def);
    assert.ok(r.program, `random Program ${i} is legal: ${r.errors.join(" | ")}`);
    for (const n of r.program.nodes) blocks.add(n.block);
  }
  for (const id of ["act.active", "act.passive", "act.channel", "act.toggle", "del.target_enemy", "del.line", "del.circle", "del.nova", "del.cone", "del.attack", "wld.zone", "cc.stun", "cc.root", "cc.slow", "dmg.direct", "dmg.dot", "def.shield", "def.heal", "mob.dash", "trg.on_attack_hit", "rch.hit", "rch.last_hit", "rch.distance", "hit.pierce"]) {
    assert.ok(blocks.has(id), `the generator uses ${id}`);
  }
  assert.ok(blocks.size >= 40, `${blocks.size} different blocks`);
  const a = randomLegalGenome(createPrng(5), preview);
  const b = randomLegalGenome(createPrng(5), preview);
  assert.equal(genomeKey(a), genomeKey(b), "same seed, same build");
  assert.notEqual(genomeKey(a), genomeKey(randomLegalGenome(createPrng(6), preview)));
});

test("search: mutation and crossover give legal builds that differ from their parents; Programs get combined", () => {
  const rng = createPrng(3);
  let combined = 0;
  for (let i = 0; i < 60; i++) {
    const a = randomLegalGenome(rng, preview);
    const b = randomLegalGenome(rng, preview);
    const m = mutate(rng, a, preview);
    assert.ok(isLegal(m, preview));
    assert.notEqual(genomeKey(m), genomeKey(a));
    const c = crossover(rng, a, b, preview);
    assert.ok(isLegal(c, preview));
    const ids = programsOf(c).map((p) => p.id);
    assert.equal(new Set(ids).size, ids.length, "ids are unique within a build");
    if (ids.filter((id) => id !== "uplink").length >= 2) combined++;
  }
  assert.ok(combined > 20, `${combined} of 60 children carry several Programs`);
  // A registered build survives the round trip, and its description names its blocks.
  const burst = fromBuildSpec(BUILDS.burst);
  assert.deepEqual(toBuildSpec(burst, "x").opening, BUILDS.burst.opening);
  assert.match(describeGenome(burst), /cc\.stun\(seconds 0\.8\)/);
  assert.ok(blocksOf(burst).includes("del.target_enemy"));
});

test("search: a purchase order and a budget give the build owned at that point", () => {
  const g = fromBuildSpec(BUILDS.burst);
  const early = buildAt(g, 900, preview);
  const late = buildAt(g, 4500, preview);
  assert.deepEqual(early.programs.map((p) => p.id), ["spike", "uplink"]);
  assert.ok(early.price <= 900 && late.price <= 4500 && late.price > 3500, `${early.price} ${late.price}`);
  assert.deepEqual(late.programs.map((p) => p.id), ["spike", "uplink", "lock"]);
  assert.ok((late.augments.compute ?? 0) >= 2, "the cycle continues after the opening");
  const plain = buildAt(augmentGenome(["weapon", "integrity"]), 1000, preview);
  assert.ok(plain.programs.length === 0 && plain.price > 700);
});

test("search: statistics: Wilson interval, price slope, ridge regression, quantiles", () => {
  const ci = wilson(50, 100);
  assert.ok(Math.abs(ci.low - 0.4038) < 0.001 && Math.abs(ci.high - 0.5962) < 0.001, JSON.stringify(ci));
  assert.deepEqual(wilson(0, 0), { low: 0, high: 1 });
  assert.ok(wilson(16, 16).low > 0.79 && wilson(0, 16).high < 0.21);
  // Wins that follow the price ratio give a positive slope; coin flips give none.
  const x: number[] = [];
  const y: number[] = [];
  const flat: number[] = [];
  const rng = createPrng(1);
  for (let i = 0; i < 2000; i++) {
    const r = rng.next() - 0.5;
    x.push(r);
    y.push(rng.next() < 1 / (1 + Math.exp(-4 * r)) ? 1 : 0);
    flat.push(rng.next() < 0.5 ? 1 : 0);
  }
  assert.ok(Math.abs(fitPriceSlope(x, y) - 4) < 0.8, `${fitPriceSlope(x, y)}`);
  assert.ok(Math.abs(fitPriceSlope(x, flat)) < 0.5);
  const b = ridge([[1, 0], [0, 1], [1, 1], [2, 1]], [2, -1, 1, 3], [1, 1, 1, 1], 1e-9);
  assert.ok(Math.abs(b[0] - 2) < 1e-6 && Math.abs(b[1] + 1) < 1e-6, JSON.stringify(b));
  assert.equal(quantile([1, 2, 3, 4, 5], 0.5), 3);
  assert.equal(quantile([1, 2, 3, 4, 5], 0.9), 4.6);
});

test("search: a job is plain data, its result is deterministic, and its key follows what it depends on", () => {
  const job: MatchJob = { map: "backstreet", mode: "1v1", seed: 4, a: { name: "burst" }, b: teamOf("cand", fromBuildSpec(BUILDS.poke)), sampleMinutes: [3, 6], maxMinutes: 40 };
  const one = runJob(job);
  const two = runJob(JSON.parse(JSON.stringify(job)) as MatchJob);
  assert.deepEqual({ ...one, wallSeconds: 0 }, { ...two, wallSeconds: 0 });
  assert.ok(one.winner === "A" || one.winner === "B");
  assert.ok(one.a.price[0] > 500 && one.b.price[0] > 500 && one.b.casts > 0, "both sides bought and the candidate cast its Programs");
  assert.equal(jobKey(job), jobKey(JSON.parse(JSON.stringify(job)) as MatchJob));
  assert.notEqual(jobKey(job), jobKey({ ...job, seed: 5 }));
  assert.notEqual(jobKey(job), jobKey({ ...job, coefficients: { stunPerSecond: 150 } }));
  // Coefficients given with the job change prices in that match.
  const dear = runJob({ ...job, coefficients: { creditsPerValue: 3.2 } });
  assert.ok(dear.a.price[1] !== one.a.price[1] || dear.winner !== one.winner || dear.minutes !== one.minutes);
});

test("search: the pool never uses more than twelve workers, eight unless asked, answers in job order, and resumes from its journal", async () => {
  assert.equal(MAX_WORKERS, 12);
  assert.ok(workerCount(64) <= 12 && workerCount(undefined) <= 8 && workerCount(2) <= 2 && workerCount(0) === 0);
  mkdirSync(TMP, { recursive: true });
  const journal = join(TMP, "journal.jsonl");
  writeFileSync(journal, "");
  const jobs: MatchJob[] = [1, 2, 3, 4].map((seed) => ({ map: "backstreet", mode: "1v1", seed, a: { name: "augments" }, b: { name: "tank" }, sampleMinutes: [3], maxMinutes: 40 }));
  const first = createPool({ workers: 2, journal });
  const a = await first.run(jobs);
  await first.close();
  assert.equal(first.stats.played, 4);
  assert.equal(readFileSync(journal, "utf8").trim().split("\n").length, 4);
  // A cut-off last line (an interrupted run) is skipped, everything else is taken from the file.
  writeFileSync(journal, readFileSync(journal, "utf8") + '{"k":"broken","r":{"win');
  const second = createPool({ workers: 0, journal });
  const b = await second.run(jobs.slice().reverse());
  await second.close();
  assert.deepEqual([second.stats.played, second.stats.fromJournal], [0, 4]);
  assert.deepEqual(b.map((o) => o.minutes), a.map((o) => o.minutes).reverse(), "results follow the order of the jobs");
  assert.ok(existsSync(journal));
});

test("search: an evaluation plays swapped sides against the reference group and stops early when the case is clear", async () => {
  const pool = createPool({ workers: 4 });
  const refs = referenceGroup(["augments", "tank"]);
  assert.ok(refs.every((r) => r.build !== undefined && r.build.dodge), "the reference group dodges");
  // A candidate that never buys anything loses everything: clear after the first rounds.
  const nothing = { name: "nothing", build: { name: "nothing", idea: "", opening: [], kit: [], plans: [["weapon"]], dodge: false, uplink: null } };
  const broke = { ...nothing, build: { ...nothing.build, opening: [{ program: { id: "dear", root: { block: "act.active", charges: { block: "act.charges", max: 10, sources: [{ block: "rch.time", seconds: 0.5 }] }, do: [{ block: "del.global", effects: [{ block: "cc.stun", seconds: 5 }, { block: "dmg.direct", amount: 5000 }] }] } } }] } };
  const o = { map: "backstreet", mode: "1v1", refs, sampleMinutes: [3, 6], maxMinutes: 40, seedBase: 50, minRounds: 2, maxRounds: 6, band: { low: 0.3, high: 0.7 }, z: 1.64 };
  const [ev, same] = await evaluateMany(pool, [broke, teamOf("plain", augmentGenome(["weapon", "integrity", "weapon", "fireRate", "plating"]))], o);
  await pool.close();
  assert.equal(ev.stopped, "below");
  assert.equal(ev.rounds, 2);
  assert.equal(ev.games, 2 * refs.length * 2, "two rounds, every reference build, both sides");
  assert.ok(ev.rate < 0.1 && ev.interval.high < 0.3);
  assert.ok(ev.records.every((r) => r.logRatio < 0), "it spent less than its opponents in every match");
  assert.deepEqual([...new Set(ev.records.map((r) => r.side))].sort(), ["A", "B"]);
  assert.ok(same.games >= ev.games && same.rate > ev.rate);
  assert.ok(same.priceAt[0] > 1000 && same.refPriceAt[0] > 1000);
});

test("search: the report ranks by win rate above expectation and names terms and blocks", () => {
  const burst = fromBuildSpec(BUILDS.burst);
  const at = buildAt(burst, 4500, preview);
  const explained = preview.explain({ augments: at.augments, programs: at.programs });
  assert.ok(!("reason" in explained));
  const shares = termShares(explained, at.programs);
  assert.ok(shares["cc.stun"] > 0.03 && shares["via del.target_enemy"] > shares["cc.stun"], JSON.stringify(shares));
  assert.ok(shares.defence > 0 && shares["res.cost runtime cost"] < 0);
  // Synthetic results: every build with a stun wins, every build without loses.
  const rng = createPrng(9);
  const entries: Entry[] = [];
  for (let i = 0; i < 24; i++) {
    const strong = i % 2 === 0;
    const genome = strong ? mutate(rng, burst, preview) : augmentGenome(["integrity", "plating", "integrity", i % 4 === 1 ? "firewall" : "weapon", "compute"].slice(0, 3 + (i % 3)));
    const wins = strong ? 28 : 6;
    const records = [];
    for (let k = 0; k < 32; k++) records.push({ ref: "r", seed: k, side: "A" as const, result: k < wins ? 1 : 0, logRatio: 0, minutes: 12 });
    entries.push({ id: `e${i}`, generation: 0, origin: "test", genome, evaluation: { name: `e${i}`, games: 32, wins, rate: wins / 32, interval: wilson(wins, 32), rounds: 2, stopped: "limit", records, priceAt: [2000], refPriceAt: [2000], kills: 0, deaths: 0, casts: 0, minutes: 12 } });
  }
  const report = analyseEntries(entries, preview, { budget: 4500, margin: 0.1, z: 1.64 });
  assert.ok(report.findings[0].excess > 0.3 && report.findings[report.findings.length - 1].excess < -0.3);
  assert.ok(report.findings[0].blocks.includes("act.active"));
  const active = report.blocks.find((b) => b.block === "act.active");
  assert.ok(active && active.strong >= 10 && active.weak === 0, JSON.stringify(active));
  const targeted = report.terms.find((t) => t.term === "via del.target_enemy");
  const defence = report.terms.find((t) => t.term === "defence");
  assert.ok(targeted && defence && targeted.coefficient > 0 && defence.coefficient < 0, "the term that goes with winning has the positive trend");
  assert.ok(report.findings[0].suspects.length > 0);
  const text = formatReport(report, 3);
  assert.match(text, /builds that win most above what their price lets expect/);
  assert.match(text, /looks too cheap/);
  assert.match(text, /== Blocks/);
});
