// Activation blocks and runtime costs: act.active, act.passive, act.channel, act.toggle, act.charges,
// act.recast, act.stage, res.cost. One resolver test and one price test per block, named by block id.
import assert from "node:assert/strict";
import { test } from "node:test";
import { hit, operative, run, runUntilApplied, send } from "../helpers.ts";
import { A, B, BURST, HIT_50, QUICK, active, cast, duel, equip, errorsOf, price, programState, recharge, runLog, targeted, termCredits, total, totalDamage, withoutBurst } from "../programs.ts";

const TIME_10 = { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 10 }] };

test("act.active resolver: a cast spends a charge, and its children run after the wind-up, not before", () => {
  const s = duel();
  const b = operative(s, B);
  equip(s, A, [targeted("zap", [HIT_50], 10, { castTime: 0.5 })]);
  const c = cast(s, A, "zap", { target: b });
  assert.equal(c.reason, null);
  assert.equal(programState(s, A, "zap").charges, 0, "the charge is spent when the wind-up starts");
  assert.equal(totalDamage(c.log, b), 0, "nothing lands during the wind-up");
  const a = operative(s, A);
  assert.ok(a.busyUntil > s.world.tick, "the Operative is busy");
  send(s, A, { type: "move", x: 30, y: 17 });
  const x0 = a.x;
  const log = runLog(s, 9);
  assert.equal(a.x, x0, "it does not walk during the wind-up");
  assert.equal(totalDamage(log, b), 0, "9 ticks in: still winding up (0.5 s = 15 ticks)");
  assert.equal(totalDamage(runLog(s, 8), b), 50, "the effect lands when the wind-up ends");
  assert.ok(a.x < x0, "and the stored move order takes over");
});

test("act.active resolver: a stun interrupts the wind-up; charge and cost stay spent", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [targeted("zap", [HIT_50], 10, { castTime: 1, cost: { block: "res.cost", bandwidth: 40 } })]);
  equip(s, B, [targeted("stun", [{ block: "cc.stun", seconds: 1 }])]);
  cast(s, A, "zap", { target: b });
  const c = cast(s, B, "stun", { target: a }, 45);
  assert.equal(c.reason, null);
  assert.equal(totalDamage(c.log, b), 0, "the interrupted cast never lands");
  assert.equal(s.world.players[A].casting, null);
  assert.ok(a.bw < a.bwMax - 30, `no refund of the 40 Bandwidth: ${a.bw}`);
});

test("act.active price: a wind-up makes a targeted Program cheaper", () => {
  const instant = total([targeted("zap", [HIT_50])]);
  const slow = total([targeted("zap", [HIT_50], 10, { castTime: 1 })]);
  assert.ok(slow < instant * 0.75, `${slow} against ${instant}`);
  assert.ok(slow > instant * 0.4, "but it is not given away");
});

test("act.passive resolver: an always-on buff is there while the owner lives, and gone when the Program is", () => {
  const s = duel();
  const a = operative(s, A);
  const aura = { id: "edge", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "weaponPower", amount: 30 }] } };
  equip(s, A, [aura]);
  run(s, 1);
  assert.equal(a.atkDamage, 80, "applied in the tick after the purchase, without an end");
  run(s, 30 * 20);
  assert.equal(a.atkDamage, 80, "20 s later it is still there");
  hit(s, a, 9999, operative(s, B));
  run(s, 1);
  assert.equal(a.alive, false);
  assert.equal(a.atkDamage, 50, "death ends it");
  run(s, 30 * 9);
  assert.equal(a.alive, true);
  run(s, 2);
  assert.equal(a.atkDamage, 80, "it returns with the owner");
  equip(s, A, []);
  run(s, 1);
  assert.equal(a.atkDamage, 50, "selling the Program ends it at once");
});

test("act.passive resolver: only blocks that can last without an end may stand in the always-on part", () => {
  const bad = { id: "x", root: { block: "act.passive", standing: [{ block: "def.heal", amount: 10 }] } };
  assert.match(errorsOf(bad).join("\n"), /def\.heal cannot be always on/);
  assert.match(errorsOf({ id: "x", root: { block: "act.passive" } }).join("\n"), /needs a "trigger" or something "standing"/);
});

test("act.passive price: an always-on stat bonus costs exactly what the Augment for it costs", () => {
  const passive = { id: "edge", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "weaponPower", amount: 30 }] } };
  // 30 Weapon Power is two weapon Augments. The Program floor is the only thing on top.
  const viaProgram = total([passive]);
  const viaAugment = total([], { weapon: 2 });
  assert.ok(viaProgram >= viaAugment, "a passive is never the cheaper way to a stat");
  assert.ok(viaProgram - viaAugment <= 26, `only the minimum price of a Program apart: ${viaProgram} against ${viaAugment}`);
  // And it compounds with purchased stats exactly as the Augment does.
  assert.equal(total([passive], { fireRate: 5 }) - total([], { fireRate: 5, weapon: 2 }), viaProgram - viaAugment);
});

test("act.channel resolver: start, ticks and end run on time; the owner stands still", () => {
  const s = duel();
  const b = operative(s, B);
  const beam = {
    id: "beam",
    root: {
      block: "act.channel",
      seconds: 2,
      interval: 0.5,
      charges: QUICK,
      onStart: [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 1, type: "override" }] }],
      onTick: [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 10, type: "override" }] }],
      onComplete: [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 100, type: "override" }] }],
    },
  };
  equip(s, A, [beam]);
  const c = cast(s, A, "beam", { target: b }, 70);
  assert.equal(c.reason, null);
  // 1 at the start, 3 ticks of 10 (at 0.5, 1.0, 1.5 s), 100 at the end (2.0 s).
  assert.equal(totalDamage(c.log, b), 131);
  assert.equal(s.world.players[A].channel, null);
});

test("act.channel resolver: the owner's own move ends it, and damage ends a breakable one; neither completes", () => {
  for (const how of ["move", "damage"]) {
    const s = duel();
    const a = operative(s, A);
    const b = operative(s, B);
    const up = { id: "up", root: { block: "act.channel", seconds: 3, breaksOnDamage: true, charges: QUICK, onComplete: [{ block: "mob.teleport" }] } };
    equip(s, A, [up]);
    assert.equal(cast(s, A, "up").reason, null);
    assert.ok(s.world.players[A].channel !== null);
    if (how === "move") {
      send(s, A, { type: "move", x: 34, y: 17 });
      runUntilApplied(s);
    } else {
      hit(s, a, 5, b);
      run(s, 1);
    }
    assert.equal(s.world.players[A].channel, null, how);
    run(s, 100);
    assert.ok(a.x > 30, `${how}: it did not teleport home`);
  }
});

test("act.channel price: the same effect is cheaper behind a channel, and cheaper still if damage breaks it", () => {
  const nuke = [{ block: "del.target_enemy", range: 10, effects: [HIT_50] }];
  const instant = total([active("n", nuke, { charges: TIME_10 })]);
  const channel = (breaks: boolean): number =>
    total([{ id: "n", root: { block: "act.channel", seconds: 3, breaksOnDamage: breaks, charges: TIME_10, onComplete: nuke } }]);
  assert.ok(channel(false) < instant, `${channel(false)} against ${instant}`);
  assert.ok(channel(true) < channel(false));
});

test("act.toggle resolver: on by a cast, off by a second one, off when the upkeep cannot be paid; groups are exclusive", () => {
  const s = duel();
  const a = operative(s, A);
  const stance = (id: string, stat: string, amount: number): unknown => ({
    id,
    root: { block: "act.toggle", group: "stance", charges: QUICK, upkeep: { block: "res.cost", energy: 30 }, while: [{ block: "st.buff", stat, amount }] },
  });
  equip(s, A, [stance("fury", "weaponPower", 40) as never, stance("guard", "plating", 40) as never]);
  assert.equal(cast(s, A, "fury", {}, 1).reason, null);
  assert.equal(a.atkDamage, 90);
  const en = a.en;
  run(s, 30);
  // 30 Energy per second upkeep against 10 per second regeneration.
  assert.ok(Math.abs(en - a.en - 20) < 0.01, `a second of upkeep: ${en - a.en}`);
  recharge(s, A);
  assert.equal(cast(s, A, "guard", {}, 1).reason, null);
  assert.deepEqual([a.atkDamage, a.plating], [50, 60], "the other stance of the group went off");
  assert.equal(cast(s, A, "guard", {}, 1).reason, null);
  assert.equal(a.plating, 20, "a second cast switches it off");
  recharge(s, A);
  cast(s, A, "fury", {}, 1);
  run(s, 30 * 6);
  assert.equal(a.atkDamage, 50, "out of Energy: the toggle switched itself off");
  assert.equal(programState(s, A, "fury").live, null);
});

test("act.toggle price: what a toggle holds is priced like the stat itself; the upkeep buys a discount", () => {
  const stance = (upkeep: number): unknown => ({
    id: "fury",
    root: { block: "act.toggle", charges: QUICK, upkeep: { block: "res.cost", energy: upkeep }, while: [{ block: "st.buff", stat: "weaponPower", amount: 30 }] },
  });
  const free = total([stance(0)]);
  assert.ok(free >= total([], { weapon: 2 }), "never cheaper than the Augments for the same stat");
  assert.ok(total([stance(40)]) <= free, "upkeep cannot make it dearer");
});

test("act.charges resolver: a new Program starts empty, fills up to its maximum and banks nothing beyond", () => {
  const s = duel();
  const b = operative(s, B);
  const two = active("two", [{ block: "del.target_enemy", range: 10, effects: [HIT_50] }], { charges: { block: "act.charges", max: 2, sources: [{ block: "rch.time", seconds: 2 }] } });
  equip(s, A, [two], {}, false);
  const ps = programState(s, A, "two");
  assert.equal(ps.charges, 0, "bought empty");
  assert.equal(cast(s, A, "two", { target: b }).reason, "noCharge");
  run(s, 60);
  assert.equal(ps.charges, 1, "one charge per 2 s");
  run(s, 300);
  assert.deepEqual([ps.charges, ps.fill], [2, 0], "full: no progress is banked");
  assert.equal(cast(s, A, "two", { target: b }).reason, null);
  assert.equal(cast(s, A, "two", { target: b }).reason, null);
  assert.equal(cast(s, A, "two", { target: b }).reason, "noCharge");
});

test("act.charges price: more stored charges cost more, a faster source costs more", () => {
  const prog = (max: number, seconds: number): unknown =>
    active("p", [{ block: "del.target_enemy", range: 10, effects: [HIT_50] }], { charges: { block: "act.charges", max, sources: [{ block: "rch.time", seconds }] } });
  assert.ok(total([prog(2, 20)]) > total([prog(1, 20)]) * 1.3, "a second charge is a second use per fight");
  assert.ok(total([prog(1, 5)]) > total([prog(1, 20)]) * 1.3);
  assert.ok(total([prog(1, 5)]) < total([prog(1, 20)]) * 4, "but four times the rate is less than four times the price");
});

const COMBO = active("combo", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 10, type: "override" }] }], {
  recast: {
    block: "act.recast",
    window: 2,
    stages: [
      { block: "act.stage", do: [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 20, type: "override" }] }] },
      { block: "act.stage", do: [{ block: "del.nova", radius: 12, effects: [{ block: "dmg.direct", amount: 40, type: "override" }] }] },
    ],
  },
});

test("act.recast resolver: further casts inside the window need no charge and run the stages in order", () => {
  const s = duel();
  const b = operative(s, B);
  equip(s, A, [COMBO]);
  const ps = programState(s, A, "combo");
  assert.equal(totalDamage(cast(s, A, "combo", { target: b }).log, b), 10);
  assert.equal(ps.charges, 0);
  assert.equal(totalDamage(cast(s, A, "combo", { target: b }).log, b), 20, "second cast: stage 1, without a charge");
  assert.equal(totalDamage(cast(s, A, "combo").log, b), 40, "third cast: stage 2, which needs no target");
  assert.equal(cast(s, A, "combo", { target: b }).reason, "noCharge", "the chain is over");
});

test("act.recast price: every further cast adds its value", () => {
  const first = active("combo", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 10, type: "override" }] }]);
  assert.ok(total([COMBO]) > total([first]) * 3, "10 + 20 + 40 against 10");
});

test("act.stage resolver: the window closes; after it the next cast starts over and needs a charge", () => {
  const s = duel();
  const b = operative(s, B);
  equip(s, A, [COMBO]);
  cast(s, A, "combo", { target: b });
  run(s, 75);
  recharge(s, A);
  assert.equal(totalDamage(cast(s, A, "combo", { target: b }).log, b), 10, "stage 0 again, not stage 1");
  assert.equal(programState(s, A, "combo").charges, 0);
});

test("act.stage price: a stage is priced like the same children in a cast of their own", () => {
  const stageOnly = COMBO.root as { recast: { stages: { do: unknown[] }[] } };
  const asCast = active("s", stageOnly.recast.stages[0].do);
  const withOne = active("combo", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 10, type: "override" }] }], {
    recast: { block: "act.recast", window: 2, stages: [stageOnly.recast.stages[0]] },
  });
  const base = active("combo", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 10, type: "override" }] }]);
  // Compared before the burst term and excluding the per-Program base fee (`programFloor` = 25): a stage inside
  // the same Program shares its base fee rather than paying a second slot fee.
  assert.ok(Math.abs(withoutBurst([withOne]) - withoutBurst([base]) - (withoutBurst([asCast]) - 25)) <= 1);
});

test("res.cost resolver: a cast pays Bandwidth, Energy and Integrity, and is refused if it cannot", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [targeted("zap", [HIT_50], 10, { cost: { block: "res.cost", bandwidth: 120, energy: 30, integrity: 100 } })]);
  assert.equal(cast(s, A, "zap", { target: b }).reason, null);
  assert.ok(Math.abs(a.bw - 180) < 1 && Math.abs(a.en - 70) < 2 && Math.abs(a.hp - 500) < 1, `${a.bw} ${a.en} ${a.hp}`);
  assert.equal(a.hurtTick, -1, "Integrity paid as a cost is not damage");
  recharge(s, A);
  cast(s, A, "zap", { target: b });
  recharge(s, A);
  assert.equal(cast(s, A, "zap", { target: b }).reason, "noBandwidth");
  a.bw = 300;
  a.hp = 90;
  assert.equal(cast(s, A, "zap", { target: b }).reason, "noIntegrity", "a cost cannot kill its owner");
  assert.equal(programState(s, A, "zap").charges, 1, "a refused cast spends nothing");
});

test("res.cost price: runtime costs lower the price, but never below half", () => {
  const prog = (cost: Record<string, number>): unknown => targeted("zap", [HIT_50], 10, { cost: { block: "res.cost", ...cost } });
  const free = total([prog({})]);
  assert.ok(total([prog({ bandwidth: 30 })]) < free);
  assert.ok(total([prog({ integrity: 30 })]) < total([prog({ bandwidth: 30 })]), "Integrity is the dearest currency");
  assert.ok(total([prog({ energy: 30 })]) > total([prog({ bandwidth: 30 })]), "Energy the cheapest");
  // The cap is on what the Program itself is worth. The burst term reads the damage per fight, which no runtime
  // cost changes, and stays as it is.
  // The cap is on the Program's variable value above the base fee (`programFloor` = 25); the smooth knee approaches
  // half asymptotically without flattening into a cliff.
  const dear = prog({ bandwidth: 1000, integrity: 2000 });
  const baseVar = withoutBurst([prog({})]) - 25;
  const dearVar = withoutBurst([dear]) - 25;
  assert.ok(dearVar >= baseVar * 0.5 - 1 && dearVar <= baseVar * 0.55 + 1, `capped near half the variable price: ${dearVar} of ${baseVar}`);
  assert.ok(Math.abs(termCredits(price([dear]), BURST) - termCredits(price([prog({})]), BURST)) < 1e-9, "the burst term is not discounted");
});
