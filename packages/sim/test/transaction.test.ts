// The whole-build transaction with Programs (v2 sections 6, 7 and 48): cost is max(0, P(new) - P(old)), booked
// atomically, only in the base or while dead, bound to a quote on request; live sustained effects reserve their
// Program's price; a rebuild does not wash away spent charges.
import assert from "node:assert/strict";
import { test } from "node:test";
import { buildPrice, commitBuild, currentPrice, quoteBuild, retainedPrograms } from "../src/index.ts";
import type { ProgramDef } from "../src/index.ts";
import { hit, operative, place, privateEvents, run, runUntilApplied, scene, send } from "./helpers.ts";
import { A, B, HIT_50, active, cast, duel, equip, programState, recharge, targeted, total } from "./programs.ts";

const charges = (seconds: number, max = 1): unknown => ({ block: "act.charges", max, sources: [{ block: "rch.time", seconds }] });
const NUKE = targeted("nuke", [{ block: "dmg.direct", amount: 150 }], 10, { charges: charges(20) });
const WARD = active("ward", [{ block: "def.shield", amount: 150, seconds: 4 }], { charges: charges(12) });

test("transaction: Programs and Augments are bought together; the cost is the difference of two whole-build prices", () => {
  const s = scene();
  const p = s.world.players[0];
  p.credits = 5000;
  const first = { augments: { weapon: 1 }, programs: [NUKE] };
  const q = quoteBuild(s.ctx, s.world, 0, first);
  assert.ok(q.ok);
  assert.equal(q.cost, buildPrice(s.ctx, first));
  assert.equal(q.price, q.cost, "from an empty build the cost is the price");
  const done = commitBuild(s.ctx, s.world, 0, first);
  assert.equal(p.credits, 5000 - q.cost);
  assert.equal(done.revision, 1);
  assert.deepEqual(p.build.programs.map((d) => d.id), ["nuke"]);
  assert.equal(p.programs[0].charges, 0, "a new Program starts empty");
  // Adding a second Program costs the difference, synergies included.
  const second = { augments: { weapon: 1 }, programs: [NUKE, WARD] };
  const q2 = quoteBuild(s.ctx, s.world, 0, second);
  assert.equal(q2.cost, buildPrice(s.ctx, second) - buildPrice(s.ctx, first));
});

test("transaction: a rebuild of equal value costs nothing, a smaller build refunds sellRefund times the drop", () => {
  const s = scene();
  const p = s.world.players[0];
  p.credits = 5000;
  const strong = { augments: {}, programs: [NUKE] };
  commitBuild(s.ctx, s.world, 0, strong);
  const afterFirst = p.credits;
  const value = buildPrice(s.ctx, strong);
  // The same value in another shape: the same Program under another name.
  const renamed = { augments: {}, programs: [{ ...NUKE, id: "other", name: "Other" }] };
  assert.equal(buildPrice(s.ctx, renamed), value);
  const swap = commitBuild(s.ctx, s.world, 0, renamed);
  assert.deepEqual([swap.cost, swap.refund], [0, 0], "equal value: no cost, no refund");
  assert.equal(p.credits, afterFirst);
  // Down: pays back sellRefund * (P(old) - P(new)).
  const down = commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [] });
  assert.deepEqual([down.ok, down.cost, down.refund], [true, 0, value]);
  assert.equal(p.credits, 5000, "full refund at sellRefund 1.0");
  assert.equal(p.spent, 0);
  assert.equal(p.price, 0);
  // Up again: costs the full price again, bringing credits back to 5000 - value.
  const up = commitBuild(s.ctx, s.world, 0, strong);
  assert.deepEqual([up.cost, up.refund], [value, 0]);
  assert.equal(p.credits, 5000 - value);
  assert.equal(p.spent, value);
  // Partial refund rate in balance overrides works symmetrically and never creates Credits out of thin air.
  const half = scene({ balance: { credits: { sellRefund: 0.5 } } });
  const hp = half.world.players[0];
  hp.credits = 5000;
  commitBuild(half.ctx, half.world, 0, strong);
  const halfDown = commitBuild(half.ctx, half.world, 0, { augments: {}, programs: [] });
  assert.equal(halfDown.refund, Math.floor(0.5 * value));
  assert.equal(hp.credits, 5000 - value + Math.floor(0.5 * value));
  assert.equal(hp.spent, value - Math.floor(0.5 * value));
});

test("transaction: a bound commit checks quote.refund and live empowered attacks reserve their Program", () => {
  const s = duel();
  const a = operative(s, A);
  const p = s.world.players[A];
  const emp = active("emp", [{ block: "del.attack", count: 2, window: 6, onHit: [{ block: "dmg.direct", amount: 80 }] }]);
  equip(s, A, [emp]);
  const empPrice = total([emp]);
  cast(s, A, "emp", {}, 1);
  place(s, a, 6, 18);
  assert.deepEqual(retainedPrograms(s.world, A, []).map((x) => x.id), ["emp"], "live empower reserves its Program");
  const whileLit = quoteBuild(s.ctx, s.world, A, { augments: {}, programs: [] });
  assert.deepEqual([whileLit.cost, whileLit.refund, whileLit.price], [0, 0, empPrice], "cannot sell empowered buff for a refund");
  // Bound commit refuses a wrong expected refund.
  run(s, 30 * 7);
  const ready = quoteBuild(s.ctx, s.world, A, { augments: {}, programs: [] });
  assert.equal(ready.refund, empPrice);
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: [] }, { revision: ready.revision, cost: 0 }).reason, "priceChanged");
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: [] }, { revision: ready.revision, cost: 0, refund: empPrice + 1 }).reason, "priceChanged");
  const sold = commitBuild(s.ctx, s.world, A, { augments: {}, programs: [] }, { revision: ready.revision, cost: 0, refund: empPrice });
  assert.deepEqual([sold.ok, sold.refund], [true, empPrice]);
  assert.equal(p.programs.length, 0);
});

test("transaction: upgrading a locked Program with a live shield only charges the incremental price", () => {
  const s = scene({ balance: { credits: { usedProgramLockSeconds: 45 } } });
  equip(s, A, [WARD]);
  cast(s, A, "ward", {}, 1);
  assert.deepEqual(retainedPrograms(s.world, A, []).map(p => p.id), ["ward"]);
  const upgrade = active("ward", [{ block: "def.shield", amount: 175, seconds: 4 }], { charges: charges(12) });
  const build = { augments: {}, programs: [upgrade] };
  const delta = buildPrice(s.ctx, build) - buildPrice(s.ctx, { augments: {}, programs: [WARD] });
  const player = s.world.players[A];
  player.credits = delta;
  const result = commitBuild(s.ctx, s.world, A, build, { revision: player.revision, cost: delta });
  assert.ok(result.ok, result.reason ?? "the purchase went through");
  assert.equal(player.credits, 0);
  assert.equal(currentPrice(s.ctx, s.world, A).total, result.price);
  assert.equal(quoteBuild(s.ctx, s.world, A, { augments: {}, programs: [] }).reason, "programSellLocked");
});

test("transaction: all or nothing: an invalid Program refuses the whole build and names every reason", () => {
  const s = scene();
  const p = s.world.players[0];
  p.credits = 5000;
  commitBuild(s.ctx, s.world, 0, { augments: { weapon: 1 }, programs: [NUKE] });
  const before = JSON.stringify([p.credits, p.spent, p.build, p.revision, p.programs.length]);
  const broken = { augments: { weapon: 3, integrity: 2 }, programs: [NUKE, active("bad", [{ block: "del.line", range: 12, width: 1, speed: 999, onHit: [HIT_50] }])] };
  const q = commitBuild(s.ctx, s.world, 0, broken);
  assert.deepEqual([q.ok, q.reason, q.cost], [false, "invalidProgram", 0]);
  assert.match(q.errors.join("\n"), /Program "bad": root\.do\[0\] \(del\.line\): "speed" must be a number between 5 and 80/);
  assert.equal(JSON.stringify([p.credits, p.spent, p.build, p.revision, p.programs.length]), before, "nothing changed, the valid parts included");
  p.credits = 10;
  assert.equal(commitBuild(s.ctx, s.world, 0, { augments: { weapon: 1 }, programs: [NUKE, WARD] }).reason, "insufficientCredits");
  assert.equal(p.programs.length, 1);
});

test("transaction: only in the own base or while dead; the refusal reaches the player with its reason", () => {
  const s = duel();
  const p = s.world.players[A];
  p.credits = 5000;
  send(s, A, { type: "commit", build: { augments: {}, programs: [NUKE] } });
  runUntilApplied(s);
  assert.equal(privateEvents(s, A, "rejected")[0].reason, "notInBase");
  assert.equal(p.programs.length, 0);
  send(s, A, { type: "commit", build: { augments: {}, programs: [{ id: "x", root: { block: "act.nothing" } } as ProgramDef] } });
  runUntilApplied(s);
  const rejected = privateEvents(s, A, "rejected")[0] as { reason: string; errors: string[] };
  assert.equal(rejected.reason, "invalidProgram");
  assert.match(rejected.errors.join("\n"), /unknown block "act\.nothing"/);
  hit(s, operative(s, A), 9999, operative(s, B));
  run(s, 1);
  send(s, A, { type: "commit", build: { augments: {}, programs: [NUKE] } });
  runUntilApplied(s);
  assert.equal(p.programs.length, 1, "a dead Operative may shop");
});

test("transaction: a quote names the build revision; a commit bound to it is refused when either has moved", () => {
  const s = scene();
  const p = s.world.players[0];
  p.credits = 5000;
  const build = { augments: {}, programs: [NUKE] };
  // Quote by command: the answer is a private event with cost, price and revision.
  send(s, 0, { type: "quote", build });
  runUntilApplied(s);
  const quoted = privateEvents(s, 0, "quote")[0] as { ok: boolean; cost: number; price: number; revision: number };
  assert.deepEqual([quoted.ok, quoted.cost, quoted.revision], [true, buildPrice(s.ctx, build), 0]);
  assert.equal(p.credits >= 5000, true, "a quote books nothing");
  // Another transaction gets in between: the quote is stale.
  commitBuild(s.ctx, s.world, 0, { augments: { plating: 1 }, programs: [] });
  const credits = p.credits;
  send(s, 0, { type: "commit", build, quote: { revision: quoted.revision, cost: quoted.cost } });
  runUntilApplied(s);
  assert.equal(privateEvents(s, 0, "rejected")[0].reason, "staleQuote");
  const fresh = privateEvents(s, 0, "quote")[0] as { cost: number; revision: number };
  assert.equal(fresh.revision, 1, "the refusal comes with the current numbers");
  assert.ok(p.credits - credits < 5, "nothing was charged");
  // Same revision, another price than quoted: refused as well, never charged at a different price.
  assert.equal(commitBuild(s.ctx, s.world, 0, build, { revision: 1, cost: fresh.cost + 1 }).reason, "priceChanged");
  const ok = commitBuild(s.ctx, s.world, 0, build, { revision: 1, cost: fresh.cost });
  assert.deepEqual([ok.ok, ok.cost, ok.revision], [true, fresh.cost, 2]);
});

test("transaction: a live sustained effect reserves its Program's price until it ends, and releasing pays nothing", () => {
  const s = duel();
  const a = operative(s, A);
  const p = s.world.players[A];
  equip(s, A, [WARD]);
  const ward = total([WARD]);
  cast(s, A, "ward", {}, 1);
  assert.equal(a.shield, 150);
  // Home, with the shield still up, the player swaps the Program for another one.
  place(s, a, 6, 18);
  const nuke = total([NUKE]);
  p.credits = 5000;
  assert.deepEqual(retainedPrograms(s.world, A, []).map((x) => x.id), ["ward"]);
  const sell = quoteBuild(s.ctx, s.world, A, { augments: {}, programs: [] });
  assert.deepEqual([sell.cost, sell.price], [0, ward], "selling it leaves the reservation: E is still worth the shield's Program");
  const swap = quoteBuild(s.ctx, s.world, A, { augments: {}, programs: [NUKE] });
  assert.equal(swap.cost, nuke, "the old Program still funds a live shield: the new one costs its whole price, not the difference");
  assert.ok(nuke > Math.max(0, nuke - ward), "without the reservation the swap would have been cheaper");
  // The same capability is not counted twice: unchanged, or under another name.
  assert.equal(quoteBuild(s.ctx, s.world, A, { augments: {}, programs: [WARD] }).cost, 0);
  assert.equal(quoteBuild(s.ctx, s.world, A, { augments: {}, programs: [{ ...WARD, id: "twin" }] }).cost, 0);
  commitBuild(s.ctx, s.world, A, { augments: {}, programs: [NUKE] });
  assert.equal(p.credits, 5000 - nuke);
  assert.equal(currentPrice(s.ctx, s.world, A).total, ward + nuke, "both are part of E while the shield lives");
  assert.equal(p.price, nuke, "the public standing price is that of the equipped build");
  assert.equal(a.shield, 150, "the shield goes on under its captured definition");
  run(s, 30 * 5);
  assert.equal(a.shield, 0);
  assert.equal(currentPrice(s.ctx, s.world, A).total, nuke, "released");
  assert.ok(p.credits <= 5000 - nuke + 60, "and nothing was paid out (only passive income came in)");
  // A bound commit notices that a reservation makes the price another one than a preview said.
  commitBuild(s.ctx, s.world, A, { augments: {}, programs: [WARD] });
  recharge(s, A);
  place(s, a, 36, 17);
  cast(s, A, "ward", {}, 1);
  place(s, a, 6, 18);
  const preview = Math.max(0, buildPrice(s.ctx, { augments: {}, programs: [NUKE] }) - p.price);
  const bound = commitBuild(s.ctx, s.world, A, { augments: {}, programs: [NUKE] }, { revision: p.revision, cost: preview });
  assert.deepEqual([bound.ok, bound.reason, bound.cost], [false, "priceChanged", nuke], "refused, with the real cost");
  assert.equal(p.programs[0].prog.id, "ward", "and nothing was booked");
});

test("transaction: shots in flight, delayed effects, DoTs, and zones all reserve their Program until resolved", () => {
  const s = duel(6);
  const a = operative(s, A);
  const pool = active("pool", [{ block: "wld.zone", radius: 3, seconds: 5, effects: [{ block: "dmg.direct", amount: 5 }] }]);
  const shot = active("shot", [{ block: "del.line", range: 14, width: 1, speed: 8, onHit: [{ block: "dmg.dot", amount: 30, seconds: 5 }] }]);
  equip(s, A, [pool, shot]);
  cast(s, A, "shot", { x: 60, y: 17 }, 1);
  assert.deepEqual(retainedPrograms(s.world, A, []).map((x) => x.id), ["shot"], "a shot in flight reserves its Program");
  run(s, 30);
  assert.ok(s.world.statuses.some((q) => q.kind === "dot"), "the damage over time is on its target");
  assert.deepEqual(retainedPrograms(s.world, A, []).map((x) => x.id), ["shot"], "and its DoT keeps reserving until it expires");
  run(s, 30 * 6);
  assert.deepEqual(retainedPrograms(s.world, A, []).map((x) => x.id), [], "once expired, the reservation releases");
  cast(s, A, "pool", {}, 1);
  assert.deepEqual(retainedPrograms(s.world, A, []).map((x) => x.id), ["pool"]);
  place(s, a, 6, 18);
  // Priced for the team size of the match: an area is priced for the further enemy Operatives the mode has.
  assert.equal(quoteBuild(s.ctx, s.world, A, { augments: {}, programs: [] }).price, total([pool], {}, { teamSize: s.ctx.teamSize }));
});

test("transaction: a rebuild does not wash away spent charges", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  const slow = (id: string, amount = 150, seconds = 60): ProgramDef => targeted(id, [{ block: "dmg.direct", amount }], 10, { charges: charges(seconds) });
  equip(s, A, [slow("ult")]);
  assert.equal(cast(s, A, "ult", { target: b }).reason, null);
  assert.equal(programState(s, A, "ult").charges, 0);
  place(s, a, 6, 18);
  const s0 = s.world.players[A];
  s0.credits = 100000;
  const tryBuild = (programs: ProgramDef[]): number[] => {
    assert.ok(commitBuild(s.ctx, s.world, A, { augments: {}, programs }).ok);
    return s0.programs.map((ps) => ps.charges);
  };
  // Selling and buying back, renaming, duplicating: none of it produces a ready charge.
  assert.deepEqual(tryBuild([]), []);
  assert.deepEqual(tryBuild([slow("ult")]), [0], "bought back: empty");
  assert.deepEqual(tryBuild([slow("ult2")]), [0], "renamed: empty");
  assert.deepEqual(tryBuild([slow("ult2"), slow("copy")]), [0, 0], "duplicated: both empty");
  // Upgrading an effect under the same id, skeleton and charges block scales progress down by price ratio so
  // cheap stubs cannot mint pre-charged power; downgrading keeps earned progress intact.
  programState(s, A, "ult2").fill = 0.5;
  assert.deepEqual(tryBuild([slow("ult2", 400)]), [0]);
  const scaledFill = programState(s, A, "ult2").fill;
  assert.ok(scaledFill > 0 && scaledFill < 0.5, `upgrade scales progress down proportionally: ${scaledFill}`);
  // Swapping to a different structural block resets charges and fill completely (no battery transmutation).
  programState(s, A, "ult2").charges = 1;
  assert.deepEqual(tryBuild([active("ult2", [{ block: "def.shield", amount: 300, seconds: 4 }], { charges: charges(60) })]), [0]);
  assert.equal(programState(s, A, "ult2").fill, 0, "structural swap resets progress");
  // A changed charges block starts over: a cheap quick recharge cannot be traded in for a slow strong one.
  programState(s, A, "ult2").charges = 1;
  assert.deepEqual(tryBuild([slow("ult2", 400, 5)]), [0], "another recharge under the same id: empty");
  // An unchanged Program keeps everything, including a charge it had.
  programState(s, A, "ult2").charges = 1;
  assert.deepEqual(tryBuild([slow("ult2", 400, 5), slow("extra")]), [1, 0]);
  // And resources are not refilled by a transaction either.
  a.bw = 40;
  commitBuild(s.ctx, s.world, A, { augments: { bandwidth: 3 }, programs: [] });
  assert.equal(a.bw, 40);
});
