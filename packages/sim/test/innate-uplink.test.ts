// The Uplink as part of every Operative (content/balance.json, `innateUplink`; balance round 2): with the switch
// on every Operative holds the Uplink from the first tick, it is not part of the price, it cannot be sold or
// replaced and its id is reserved. With the switch off the rules are those from before the switch.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { ProgramDef } from "../src/index.ts";
import { buildPlayerView, buildPrice, commitBuild, createContext, createPreview, createWorld, hashWorld, innatePrograms, mergeBalance, quoteBuild, step } from "../src/index.ts";
import { loadBalance, loadMap, loadModes, operative, place, privateEvents, run, runUntilApplied, scene, send } from "./helpers.ts";
import { A, cast, programState, targeted } from "./programs.ts";

const NUKE = targeted("nuke", [{ block: "dmg.direct", amount: 150 }], 10, { charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 20 }] } });

function shippedUplink(): ProgramDef {
  const data = loadBalance().innateUplink;
  assert.ok(data, "balance.json has the block innateUplink");
  return data.definition as ProgramDef;
}

test("defaults: balance.json ships the innate Uplink switched on, with a legal definition under the id uplink", () => {
  const data = loadBalance().innateUplink;
  assert.ok(data);
  assert.equal(data.enabled, true, "to switch it off: innateUplink.enabled false (and this expectation)");
  const s = scene({ uplink: true });
  const innate = innatePrograms(s.ctx.rules);
  assert.equal(innate.length, 1);
  assert.equal(innate[0].id, "uplink");
  assert.equal(innate[0].innate, true);
  assert.equal(innate[0].kind, "channel");
  assert.equal(innatePrograms(scene().ctx.rules).length, 0, "switched off there is none");
});

test("innate Uplink: every Operative holds it from the first tick, empty, outside its build and outside the price", () => {
  const s = scene({ uplink: true });
  for (const p of s.world.players) {
    assert.deepEqual(p.programs.map((ps) => ps.prog.id), ["uplink"], "held: it has a state and can be cast");
    assert.deepEqual(p.build.programs, [], "not bought: the build is what was bought");
    assert.equal(p.programs[0].charges, 0, "it starts without a charge, like a Program that was just bought");
    assert.equal(p.price, 0);
    assert.equal(p.revision, 0);
  }
  const view = buildPlayerView(s.ctx, s.world, 0);
  assert.deepEqual(view.self.build.programs, []);
  assert.deepEqual(view.self.programs.map((ps) => ps.id), ["uplink"], "its charge is in the own view");
  assert.equal(view.self.buildPrice, 0);
  for (const info of view.players) {
    assert.deepEqual(info.build.programs, [], "nobody's public build lists it: it is in the balance data, the same for all");
    assert.equal(info.buildPrice, 0);
  }
});

test("innate Uplink: it recharges, channels and takes its owner home without a purchase", () => {
  const s = scene({ uplink: true });
  const a = operative(s, A);
  place(s, a, 40, 20);
  const seconds = ((shippedUplink().root as { charges: { sources: { seconds: number }[] } }).charges.sources[0].seconds) as number;
  run(s, seconds * 30 + 3);
  assert.equal(programState(s, A, "uplink").charges, 1);
  assert.equal(cast(s, A, "uplink", {}, 30).reason, null);
  assert.ok(Math.abs(a.x - 40) < 0.01, "still channelling after a second");
  run(s, 5 * 30);
  assert.ok(Math.abs(a.x - 40) > 10, "at its base after the channel");
  assert.equal(s.world.players[A].credits, s.ctx.rules.credits.start + Math.floor((s.world.tick * s.ctx.rules.credits.passivePerSecond) / 30), "nothing was paid for it");
});

test("innate Uplink: a build with it, without it and with a copy of it costs the same, and it stays in all three", () => {
  const s = scene({ uplink: true });
  const plain = scene();
  const p = s.world.players[0];
  p.credits = 5000;
  const uplink = shippedUplink();
  const bare = { augments: { weapon: 1 }, programs: [NUKE] };
  const listed = { augments: { weapon: 1 }, programs: [uplink, NUKE] };
  const copied = { augments: { weapon: 1 }, programs: [NUKE, JSON.parse(JSON.stringify(uplink)) as ProgramDef] };
  const price = buildPrice(plain.ctx, bare);
  assert.ok(price > 0);
  assert.equal(buildPrice(s.ctx, bare), price, "the price of the purchases alone");
  assert.equal(buildPrice(s.ctx, listed), price);
  assert.equal(buildPrice(s.ctx, copied), price);
  assert.ok(buildPrice(plain.ctx, listed) > price, "with the switch off the Uplink is bought and has a price");
  assert.equal(quoteBuild(s.ctx, s.world, 0, listed).cost, price);
  const done = commitBuild(s.ctx, s.world, 0, bare);
  assert.ok(done.ok, done.reason ?? "");
  assert.equal(done.cost, price);
  assert.deepEqual(p.build.programs.map((d) => d.id), ["nuke"], "the build is what was bought");
  assert.deepEqual(p.programs.map((ps) => ps.prog.id), ["nuke", "uplink"], "the Uplink stays, after what was bought");
  assert.equal(p.price, price);
  // A build that lists the Uplink is the same build: the entry is dropped, nothing is charged, nothing doubles.
  const same = commitBuild(s.ctx, s.world, 0, listed);
  assert.deepEqual([same.ok, same.cost], [true, 0]);
  assert.deepEqual(p.programs.map((ps) => ps.prog.id), ["nuke", "uplink"]);
  // Selling everything: the Uplink is not for sale.
  const empty = commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [] });
  assert.ok(empty.ok);
  assert.deepEqual(p.build.programs, []);
  assert.deepEqual(p.programs.map((ps) => ps.prog.id), ["uplink"]);
  assert.equal(p.price, 0);
  // The preview a client or a script uses says the same.
  const preview = createPreview(s.ctx.balance, s.ctx.pricingData, s.ctx.windowTicks, s.ctx.teamSize);
  assert.equal(preview.price(listed), price);
  assert.equal(preview.price(bare), price);
});

test("innate Uplink: a rebuild keeps its charge and its progress", () => {
  const s = scene({ uplink: true });
  const p = s.world.players[0];
  p.credits = 5000;
  run(s, 20 * 30);
  const before = programState(s, A, "uplink").fill;
  assert.ok(before > 0, "half way to its charge");
  assert.ok(commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [NUKE] }).ok);
  assert.equal(programState(s, A, "uplink").fill, before, "a transaction does not reset it");
  run(s, 25 * 30);
  assert.equal(programState(s, A, "uplink").charges, 1);
  assert.ok(commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [] }).ok);
  assert.equal(programState(s, A, "uplink").charges, 1, "and does not take its charge");
});

test("innate Uplink: its id is reserved; another Program under it is refused with a reason, and nothing changes", () => {
  const s = scene({ uplink: true });
  const p = s.world.players[0];
  p.credits = 5000;
  const faster = JSON.parse(JSON.stringify(shippedUplink())) as { id: string; root: { seconds: number } };
  faster.root.seconds = 2;
  const q = commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [faster] });
  assert.equal(q.ok, false);
  assert.equal(q.reason, "invalidProgram");
  assert.match(q.errors.join(" "), /reserved/);
  assert.equal(p.credits, 5000);
  assert.deepEqual(p.build.programs, []);
  // The same Program under an id of its own is a purchase like any other, next to the innate one.
  const own = { ...faster, id: "express", name: "Express" };
  const done = commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [own] });
  assert.ok(done.ok, done.reason ?? "");
  assert.ok(done.cost > 0);
  assert.deepEqual(p.programs.map((ps) => ps.prog.id), ["express", "uplink"]);
  // Through the command pipeline the refusal reaches the player.
  send(s, 0, { type: "commit", build: { augments: {}, programs: [faster] } });
  runUntilApplied(s);
  const refused = privateEvents(s, 0, "rejected")[0] as { reason: string; errors: string[] };
  assert.equal(refused.reason, "invalidProgram");
  assert.match(refused.errors.join(" "), /reserved/);
});

test("innate Uplink: with the switch off a world is the world from before the switch, tick for tick", () => {
  const map = loadMap("backstreet");
  const mode = loadModes()["1v1"];
  const off = mergeBalance(loadBalance(), { innateUplink: { enabled: false } });
  const without = JSON.parse(JSON.stringify(off)) as Record<string, unknown>;
  delete without.innateUplink;
  const a = createWorld(createContext(map, off, mode), 3);
  const ctxB = createContext(map, without as never, mode);
  const b = createWorld(ctxB, 3);
  const ctxA = createContext(map, off, mode);
  assert.equal(a.players[0].programs.length, 0);
  for (let t = 0; t < 600; t++) {
    step(ctxA, a);
    step(ctxB, b);
  }
  assert.equal(hashWorld(a), hashWorld(b));
  // Switched on, the state differs (every seat holds a Program), and two runs of it agree.
  const on = mergeBalance(loadBalance(), { innateUplink: { enabled: true } });
  const ctxC = createContext(map, on, mode);
  const c = createWorld(ctxC, 3);
  const d = createWorld(ctxC, 3);
  for (let t = 0; t < 600; t++) {
    step(ctxC, c);
    step(ctxC, d);
  }
  assert.equal(hashWorld(c), hashWorld(d));
  assert.notEqual(hashWorld(c), hashWorld(a));
});
