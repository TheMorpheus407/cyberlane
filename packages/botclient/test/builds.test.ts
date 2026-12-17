// Bots with Programs: the builds are legal and affordable, the bots buy them through quotes and use them, and
// the dodging bot behaves as the price function's reference model says a dodging target does.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Command } from "@cyberlane/sim";
import { DEFAULT_CATALOGUE, DEFAULT_PRICING, buildPlayerView, createPreview, findStep, isWellFormed, safeDistance, step, submitCommand, teamName } from "@cyberlane/sim";
import type { Bot } from "../src/index.ts";
import { BUILDS, BUILD_NAMES, createBot, createDodgeOnly } from "../src/index.ts";
import { createBrain } from "../src/brain.ts";
import { shopCommand } from "../src/shop.ts";
import type { Scene } from "../../sim/test/helpers.ts";
import { loadBalance, operative, place, scene } from "../../sim/test/helpers.ts";
import { A, B, active, duel, equip, recharge, runLog, totalDamage } from "../../sim/test/programs.ts";

function bot(s: Scene, type: string, seat: number, seed = 7): Bot {
  const p = s.world.players[seat];
  return createBot(type, {
    seat,
    team: teamName(p.team),
    slot: p.slot,
    teamSize: s.ctx.teamSize,
    seed,
    tickRate: s.ctx.rules.tickRate,
    windowTicks: s.ctx.windowTicks,
    map: s.ctx.map,
    balance: s.ctx.balance,
    mode: s.ctx.mode,
    pricing: DEFAULT_PRICING,
    lane: "mid",
  });
}

/** Runs windows the way the match runner does: view in, commands out, nothing else. */
function play(s: Scene, bots: (Bot | null)[], windows: number, onCommand?: (seat: number, cmd: Command) => void): void {
  for (let w = 0; w < windows && s.world.winner === -1; w++) {
    for (let seat = 0; seat < bots.length; seat++) {
      const b = bots[seat];
      if (!b) continue;
      for (const cmd of b.onWindow(buildPlayerView(s.ctx, s.world, seat))) {
        assert.ok(isWellFormed(cmd), `seat ${seat} sent a malformed command: ${JSON.stringify(cmd)}`);
        assert.ok(submitCommand(s.ctx, s.world, seat, cmd), "accepted into the buffer");
        onCommand?.(seat, cmd);
      }
    }
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  }
}

test("builds: every opening is a sequence of legal builds, and its first Program is affordable from the start", () => {
  const preview = createPreview(loadBalance(), DEFAULT_PRICING, 3);
  const START = loadBalance().credits.start;
  assert.deepEqual(BUILD_NAMES.slice().sort(), Object.keys(BUILDS).sort());
  for (const name of BUILD_NAMES) {
    const spec = BUILDS[name];
    const build = { augments: {} as Record<string, number>, programs: [] as unknown[] };
    let last = 0;
    let first = true;
    for (const stepOf of spec.opening) {
      if ("program" in stepOf) build.programs.push(stepOf.program);
      else if ("augment" in stepOf) build.augments[stepOf.augment] = (build.augments[stepOf.augment] ?? 0) + 1;
      const p = preview.price(build);
      assert.ok(p >= 0, `${name}: opening step ${JSON.stringify(stepOf).slice(0, 40)} is a legal build`);
      assert.ok(p >= last, `${name}: prices only go up along the opening`);
      if (first) assert.ok(p <= START, `${name}: the first purchase costs ${p}, within the ${START} starting Credits`);
      first = false;
      last = p;
    }
    for (const k of spec.kit) assert.ok(spec.opening.some((o) => "program" in o && o.program.id === k.id), `${name}: tactic for ${k.id} has its Program`);
  }
});

test("builds: a bot buys its opening with bound quotes and no transaction is refused", () => {
  for (const name of ["poke", "tank"]) {
    const s = scene({ waves: true, armedStructures: true });
    const bots = [bot(s, name, 0), null, null, null];
    const refused: string[] = [];
    let bound = 0;
    s.world.players[0].credits = 3000;
    play(s, bots, 40, (_seat, cmd) => {
      if (cmd.type === "commit" && cmd.quote) bound++;
    });
    for (const ev of s.world.seatEvents[0]) if (ev.type === "rejected") refused.push(ev.reason);
    const p = s.world.players[0];
    assert.ok(bound >= 1, `${name}: commits carry the quote they rely on`);
    assert.ok(p.build.programs.length >= 3, `${name}: bought ${p.build.programs.map((d) => d.id).join(", ")}`);
    assert.equal(p.spent, p.price, `${name}: paid exactly the price of the build`);
    assert.deepEqual(refused, []);
    assert.ok(p.revision <= 2, `${name}: one transaction for everything it could afford, not one per window`);
  }
});

test("builds: the bots use their Programs in a fight", () => {
  const s = scene({ waves: false });
  const used: Record<string, number> = {};
  const bots = [bot(s, "burst", 0), null, bot(s, "tank", 2), null];
  for (const seat of [0, 2]) s.world.players[seat].credits = 4000;
  play(s, bots, 12);
  // Both have shopped in their bases. Put them face to face with full charges.
  place(s, operative(s, 0), 36, 17);
  place(s, operative(s, 2), 42, 17);
  for (const seat of [0, 2]) recharge(s, seat);
  play(s, bots, 120, (seat, cmd) => {
    if (cmd.type === "cast") used[`${seat}:${cmd.program}`] = (used[`${seat}:${cmd.program}`] ?? 0) + 1;
  });
  assert.ok(used["0:lock"] >= 1 && used["0:spike"] >= 1, `burst casts its stun and its nuke: ${JSON.stringify(used)}`);
  assert.ok(used["2:bulwark"] >= 1, `the tank shields itself when hurt: ${JSON.stringify(used)}`);
});

test("builds: a bot goes home by Uplink when the way is long and nobody is near", () => {
  const s = scene({ waves: false });
  const b = bot(s, "poke", 0);
  s.world.players[0].credits = 800;
  play(s, [b], 12);
  const e = operative(s, 0);
  assert.ok(s.world.players[0].build.programs.some((d) => d.id === "uplink"));
  recharge(s, 0);
  // 32 m from home, outside the enemy tower's reach, with enough Credits to want to shop.
  place(s, e, 38, 17);
  s.world.players[0].credits = 5000;
  let casts = 0;
  let moves = 0;
  play(s, [b], 38, (_seat, cmd) => {
    if (cmd.type === "cast" && cmd.program === "uplink") casts++;
    if (cmd.type === "move") moves++;
  });
  assert.equal(casts, 1, "it channels once");
  assert.equal(moves, 0, "and holds still: a step would end the channel");
  assert.ok(Math.abs(e.x - 38) < 0.01, "3.8 s in: still channelling where it stood");
  play(s, [b], 8);
  assert.ok(e.x < 12, `home after the 4 s channel; the walk would have taken 6.4 s: x = ${e.x}`);
  play(s, [b], 10);
  assert.ok(s.world.players[0].revision >= 2, "where it shops");
});

// ---- the dodging bot against the reference model ---------------------------------------------------------------

/** Fires one shot at a dodging bot standing `distance` metres away; returns true if it hit. */
function shotHits(distance: number, speed: number, width: number, castTime: number): boolean {
  const s = duel(distance);
  const target = operative(s, B);
  // Along y = 15.5 there is room to step out to either side without a structure in the way.
  place(s, operative(s, A), 30, 15.5);
  place(s, target, 30 + distance, 15.5);
  equip(s, A, [active("shot", [{ block: "del.line", range: 40, width, speed, onHit: [{ block: "dmg.direct", amount: 10, type: "override" }] }], { castTime })]);
  // The dodging part of the dodger alone: no lane to play, nothing to do but step out.
  const dodger = dodgeOnly(s, B);
  let hit = false;
  submitCommand(s.ctx, s.world, A, { type: "cast", program: "shot", x: target.x, y: target.y });
  for (let w = 0; w < 80 && !hit; w++) {
    for (const cmd of dodger.onWindow(buildPlayerView(s.ctx, s.world, B))) submitCommand(s.ctx, s.world, B, cmd);
    hit = totalDamage(runLog(s, s.ctx.windowTicks), target) > 0;
  }
  return hit;
}

function dodgeOnly(s: Scene, seat: number): Bot {
  const p = s.world.players[seat];
  return createDodgeOnly({
    seat,
    team: teamName(p.team),
    slot: p.slot,
    teamSize: s.ctx.teamSize,
    seed: 7,
    tickRate: s.ctx.rules.tickRate,
    windowTicks: s.ctx.windowTicks,
    map: s.ctx.map,
    balance: s.ctx.balance,
    mode: s.ctx.mode,
    lane: "mid",
  });
}

test("dodger: a shot hits it inside the safe distance of the reference model and misses beyond it", () => {
  // The price function's model: radius 0.5 m, speed 5 m/s, reaction two command windows (0.2 s).
  const cases: [number, number, number][] = [
    [20, 1.2, 0],
    [30, 1.0, 0],
    [14, 2.0, 0.2],
    [24, 1.4, 0.3],
  ];
  for (const [speed, width, castTime] of cases) {
    const safe = safeDistance(speed, width, castTime, 0.5, 5, 0.2);
    let lastHit = 0;
    let firstMiss = Infinity;
    for (let d = 2; d <= 16; d += 0.5) {
      if (shotHits(d, speed, width, castTime)) lastHit = d;
      else firstMiss = Math.min(firstMiss, d);
    }
    // One clean boundary: every shorter shot hits, every longer one is dodged.
    assert.ok(firstMiss > lastHit || firstMiss === Infinity, `speed ${speed}, width ${width}, wind-up ${castTime}: hits to ${lastHit} m, first miss at ${firstMiss} m`);
    // The simulation gives the target one tick more than the formula (a shot flies from the tick after its
    // launch) and it measures to the target's edge; within a metre and a half the two agree.
    assert.ok(Math.abs(lastHit - safe) <= 1.5, `speed ${speed}, width ${width}, wind-up ${castTime}: model says ${safe.toFixed(2)} m, the bot is hit up to ${lastHit} m`);
  }
});

test("dodger: it leaves a telegraphed circle and a wound-up area if there is time, and is hit by a targeted cast", () => {
  const run = (program: unknown, aim: { x?: number; y?: number; target?: boolean }): number => {
    const s = duel(6);
    const target = operative(s, B);
    equip(s, A, [program as never]);
    const dodger = dodgeOnly(s, B);
    const cmd: Record<string, unknown> = { type: "cast", program: "p" };
    if (aim.target) cmd.target = target.alias[0];
    else {
      cmd.x = aim.x;
      cmd.y = aim.y;
    }
    submitCommand(s.ctx, s.world, A, cmd);
    let dmg = 0;
    for (let w = 0; w < 40; w++) {
      for (const c of dodger.onWindow(buildPlayerView(s.ctx, s.world, B))) submitCommand(s.ctx, s.world, B, c);
      dmg += totalDamage(runLog(s, s.ctx.windowTicks), target);
    }
    return dmg;
  };
  const hit = { block: "dmg.direct", amount: 10, type: "override" };
  // Radius 2 with 1.5 s of warning: it needs (2 + 0.5) / 5 + 0.2 = 0.7 s. It gets out.
  assert.equal(run(active("p", [{ block: "del.circle", range: 10, radius: 2, delay: 1.5, effects: [hit] }]), { x: 42, y: 17 }), 0);
  // The same circle with 0.4 s of warning cannot be left.
  assert.equal(run(active("p", [{ block: "del.circle", range: 10, radius: 2, delay: 0.4, effects: [hit] }]), { x: 42, y: 17 }), 10);
  // A strip 2 m wide wound up for a second: out. Without a wind-up: hit.
  assert.equal(run(active("p", [{ block: "del.line_area", range: 9, width: 2, effects: [hit] }], { castTime: 1 }), { x: 42, y: 17 }), 0);
  assert.equal(run(active("p", [{ block: "del.line_area", range: 9, width: 2, effects: [hit] }]), { x: 42, y: 17 }), 10);
  // Nothing helps against a targeted cast, wind-up or not.
  assert.equal(run(active("p", [{ block: "del.target_enemy", range: 10, effects: [hit] }], { castTime: 1 }), { target: true }), 10);
});

test("dodger: a wind-up it can see is dodged earlier than a shot it only sees in flight", () => {
  // Wind-up 0.5 s, speed 14, width 1.2: by the model the shot is dodgeable at every distance if the target reads
  // the wind-up, and to 14 x 0.42 = 5.9 m if it only reacts to the shot itself.
  const withWindup = safeDistance(14, 1.2, 0.5, 0.5, 5, 0.2);
  assert.equal(withWindup, 0);
  assert.equal(shotHits(4, 14, 1.2, 0.5), false, "it used the wind-up");
  assert.equal(shotHits(4, 14, 1.2, 0), true, "without a wind-up the same shot hits at 4 m");
});

test("shop: botclient buys and sells through core catalogue steps with bound refunds", () => {
  const s = scene({ waves: false });
  const p = s.world.players[0];
  const passive = findStep(s.ctx.pricing, { augments: {} }, "add:splitfire", DEFAULT_CATALOGUE);
  assert.ok(passive);
  const range = findStep(s.ctx.pricing, passive.build, "stat:attackRange:up", DEFAULT_CATALOGUE);
  assert.ok(range);
  const startingCredits = range.price;
  p.credits = startingCredits;
  const init = {
    seat: 0,
    team: teamName(p.team),
    slot: p.slot,
    teamSize: s.ctx.teamSize,
    seed: 7,
    tickRate: s.ctx.rules.tickRate,
    windowTicks: s.ctx.windowTicks,
    map: s.ctx.map,
    balance: s.ctx.balance,
    mode: s.ctx.mode,
    pricing: DEFAULT_PRICING,
    lane: "mid",
  };
  const buyBrain = createBrain(init, false, [{ step: "add:splitfire" }, { step: "stat:attackRange:up" }], []);
  const buyCmd = shopCommand(buyBrain, buildPlayerView(s.ctx, s.world, 0));
  assert.ok(buyCmd && buyCmd.type === "commit");
  assert.ok(submitCommand(s.ctx, s.world, 0, buyCmd));
  for (let i = 0; i < s.ctx.windowTicks * 2; i++) step(s.ctx, s.world);
  assert.equal(p.build.augments.attackRange, 1);
  assert.ok(p.build.programs.some((d) => d.id === "splitfire"));
  const creditsAfterBuy = p.credits;
  const priceAfterBuy = p.price;
  assert.equal(priceAfterBuy, startingCredits);
  assert.ok(creditsAfterBuy >= startingCredits - priceAfterBuy);

  const sellBrain = createBrain(init, false, [{ remove: "splitfire" }, { step: "stat:attackRange:down" }], []);
  const sellCmd = shopCommand(sellBrain, buildPlayerView(s.ctx, s.world, 0));
  assert.ok(sellCmd && sellCmd.type === "commit" && sellCmd.quote && (sellCmd.quote.refund ?? 0) > 0);
  assert.ok(submitCommand(s.ctx, s.world, 0, sellCmd));
  for (let i = 0; i < s.ctx.windowTicks * 2; i++) step(s.ctx, s.world);
  assert.equal(p.build.augments.attackRange, 0);
  assert.equal(p.build.programs.length, 0);
  assert.equal(p.price, 0);
  assert.equal(sellCmd.quote.refund, priceAfterBuy);
  assert.ok(p.credits >= startingCredits, "full refund restored credits");
});
