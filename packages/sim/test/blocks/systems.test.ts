// Recharge sources, triggers, stacks, recharge boosts, conditions and world objects: rch.time, rch.hit,
// rch.last_hit, rch.takedown, rch.damage_taken, rch.distance, rch.still, rch.cover, rch.catch,
// trg.on_attack_hit, trg.periodic, stk.stack, cd.reduce, cnd.hp, cnd.time_in_state, wld.zone, wld.trap.
import assert from "node:assert/strict";
import { test } from "node:test";
import { DEFAULT_PRICING, commitBuild, createDrone, seenByTeam } from "../../src/index.ts";
import type { Entity } from "../../src/index.ts";
import { hit, operative, place, run, scene, send } from "../helpers.ts";
import type { Scene } from "../helpers.ts";
import { A, B, HIT_50, active, cast, duel, equip, errorsOf, price, programState, recharge, runLog, targeted, termCredits, total, totalDamage, withoutBurst } from "../programs.ts";

const near = (a: number, b: number, eps = 1e-6): boolean => Math.abs(a - b) <= eps;

/** A Program that recharges only through the given source (no time), to observe that source alone. */
function fedBy(source: Record<string, unknown>, max = 3): unknown {
  return { id: "p", root: { block: "act.active", charges: { block: "act.charges", max, sources: [source] }, do: [{ block: "del.target_enemy", range: 10, effects: [HIT_50] }] } };
}

function ratePerMinute(source: Record<string, unknown>, augments: Record<string, number> = {}): number {
  return price([fedBy(source)], augments).programs[0].usesPerMinute;
}

function drone(s: Scene, team: 0 | 1, x: number, y: number, hp = 300): Entity {
  const d = createDrone(s.ctx, s.world, team, 0, "melee", x, y);
  d.baseSpeed = 0;
  d.speed = 0;
  d.atkDamage = 0;
  d.baseAtkDamage = 0;
  d.hp = hp;
  place(s, d, x, y);
  return d;
}

// ---- recharge sources -------------------------------------------------------------------------------------------

test("rch.time resolver: a charge every so many seconds, also while dead", () => {
  const s = duel();
  equip(s, A, [fedBy({ block: "rch.time", seconds: 2 }) as never], {}, false);
  const ps = programState(s, A, "p");
  run(s, 59);
  assert.equal(ps.charges, 0);
  run(s, 2);
  assert.equal(ps.charges, 1);
  hit(s, operative(s, A), 9999, operative(s, B));
  run(s, 60);
  assert.equal(operative(s, A).alive, false);
  assert.equal(ps.charges, 2, "time runs on while dead");
});

test("rch.time price: time is the most expensive source", () => {
  // The same nominal rate, one charge per 6 s, from different sources.
  const time = ratePerMinute({ block: "rch.time", seconds: 6 });
  assert.equal(time, 10);
  const others = [
    ratePerMinute({ block: "rch.hit", count: 6, classes: ["enemyOperative"] }),
    ratePerMinute({ block: "rch.hit", count: 6, classes: ["enemyDrone"] }),
    ratePerMinute({ block: "rch.distance", metres: 30 }),
    ratePerMinute({ block: "rch.still", seconds: 6 }),
    ratePerMinute({ block: "rch.cover", seconds: 6 }),
  ];
  for (const r of others) assert.ok(r < time, `every other source delivers less than time at the same nominal rate: ${r}`);
  assert.ok(total([fedBy({ block: "rch.time", seconds: 6 })]) > total([fedBy({ block: "rch.still", seconds: 6 })]));
});

test("rch.hit resolver: counts direct hits on the named classes, by attacks, Programs or both; pulses do not count", () => {
  const s = duel(5);
  const b = operative(s, B);
  const d = drone(s, 1, 39, 19);
  const own = drone(s, 0, 34, 19);
  const prog = (id: string, source: Record<string, unknown>, effect: unknown = HIT_50): unknown => ({
    id,
    root: { block: "act.active", charges: { block: "act.charges", max: 5, sources: [source] }, do: [{ block: "del.target_enemy", range: 10, effects: [effect] }] },
  });
  equip(
    s,
    A,
    [
      prog("ops", { block: "rch.hit", count: 2 }),
      prog("drones", { block: "rch.hit", count: 1, classes: ["enemyDrone", "ownDrone"], with: "attack" }),
      prog("spell", { block: "rch.hit", count: 1, with: "program" }, { block: "dmg.dot", amount: 10, seconds: 2 }),
      prog("timed", { block: "rch.time", seconds: 5 }),
    ] as never,
    {},
    false,
  );
  const state = (id: string): number => programState(s, A, id).charges + programState(s, A, id).fill;
  hit(s, b, 1, operative(s, A));
  assert.deepEqual([state("ops"), state("drones"), state("spell")], [0.5, 0, 0], "an attack on an Operative: half a charge for the first only");
  hit(s, d, 1, operative(s, A));
  hit(s, own, 1, operative(s, A));
  assert.deepEqual([state("ops"), state("drones")], [0.5, 2], "attacks on an enemy and on an own Drone");
  // Structural rule (Feedback): a Program that recharges from Program hits (`ops`) never recharges itself or another such Program (`spell`).
  programState(s, A, "ops").charges = 1;
  programState(s, A, "ops").fill = 0;
  cast(s, A, "ops", { target: b });
  assert.deepEqual([state("ops"), state("spell")], [0, 0], "rch.hit(any|program) hits do not self-recharge or ping-pong");
  // A normal time-recharged Program (`timed`) DOES recharge both `ops` (any) and `spell` (program); DoT pulses count for nothing.
  programState(s, A, "timed").charges = 1;
  cast(s, A, "timed", { target: b });
  assert.deepEqual([state("ops"), state("spell")], [0.5, 1], "direct hit of a non-hit-recharging Program fills ops and spell");
  cast(s, A, "spell", { target: b }, 80);
  assert.deepEqual([state("ops"), state("spell")], [0.5, 0], "the pulses of the damage over time were not hits");
});

test("rch.hit price: the rate follows the purchased fire rate and how deniable the class is", () => {
  const op = ratePerMinute({ block: "rch.hit", count: 3, classes: ["enemyOperative"], with: "attack" });
  const dr = ratePerMinute({ block: "rch.hit", count: 3, classes: ["enemyDrone"], with: "attack" });
  const both = ratePerMinute({ block: "rch.hit", count: 3, classes: ["enemyOperative", "enemyDrone"], with: "attack" });
  assert.ok(op < dr && dr < both, "Drones are easier to find than Operatives; both are easier still");
  assert.ok(near(ratePerMinute({ block: "rch.hit", count: 3, classes: ["enemyOperative"], with: "attack" }, { fireRate: 10 }), op * 2, 0.01), "twice the attacks, twice the charges");
  // Program hits count on top, at the most a build reaches per minute; they do not follow the fire rate.
  const any = ratePerMinute({ block: "rch.hit", count: 3, classes: ["enemyOperative"] });
  assert.ok(any > op && near(ratePerMinute({ block: "rch.hit", count: 3, classes: ["enemyOperative"] }, { fireRate: 10 }) - any, op, 0.01));
});

test("rch.last_hit resolver: killing blows on the named classes; a deny is a last hit on an own Drone", () => {
  const s = duel(5);
  const a = operative(s, A);
  equip(s, A, [fedBy({ block: "rch.last_hit", count: 2, classes: ["enemyDrone"] }) as never], {}, false);
  const ps = programState(s, A, "p");
  hit(s, drone(s, 1, 39, 19, 10), 50, a);
  run(s, 1);
  assert.equal(ps.fill, 0.5);
  hit(s, drone(s, 0, 34, 19, 10), 50, a);
  run(s, 1);
  assert.equal(ps.fill, 0.5, "an own Drone is another class");
  hit(s, drone(s, 1, 39, 19, 10), 50, a);
  run(s, 1);
  assert.equal(ps.charges, 1);
});

test("rch.last_hit price: the rate is bounded by the Drones a lane delivers", () => {
  // 6 Drones per wave and a siege Drone every third wave, every 30 s: 12.67 per minute; 70 % can be had
  // (measured: 8.7 last hits per minute at the 90th percentile on a solo lane).
  assert.ok(near(ratePerMinute({ block: "rch.last_hit", count: 1, classes: ["enemyDrone"] }), 12.6667 * 0.7, 0.01));
  assert.ok(ratePerMinute({ block: "rch.last_hit", count: 1, classes: ["enemyOperative"] }) < 1);
});

test("rch.takedown resolver: kills and assists on enemy Operatives", () => {
  const s = duel(5);
  const b = operative(s, B);
  equip(s, A, [fedBy({ block: "rch.takedown", count: 1 }) as never], {}, false);
  equip(s, 1, [fedBy({ block: "rch.takedown", count: 2 }) as never], {}, false);
  hit(s, b, 10, operative(s, 1));
  hit(s, b, 9999, operative(s, A));
  run(s, 1);
  assert.equal(programState(s, A, "p").charges, 1, "the kill");
  assert.equal(programState(s, 1, "p").fill, 0.5, "the assist counts as well");
});

test("rch.takedown price: takedowns are rare and deniable, so the source is cheap", () => {
  assert.ok(ratePerMinute({ block: "rch.takedown", count: 1 }) < 1);
  assert.ok(total([fedBy({ block: "rch.takedown", count: 1 })]) < total([fedBy({ block: "rch.time", seconds: 30 })]));
});

test("rch.damage_taken resolver: actual Integrity lost to the named classes (excludes shield absorption)", () => {
  const s = duel(5);
  const a = operative(s, A);
  equip(s, A, [fedBy({ block: "rch.damage_taken", amount: 200, classes: ["enemyOperative"] }) as never], {}, false);
  const ps = programState(s, A, "p");
  hit(s, a, 100, operative(s, B));
  assert.equal(ps.fill, 0.5);
  hit(s, a, 100, drone(s, 1, 38, 19));
  assert.equal(ps.fill, 0.5, "a Drone is another class");
  hit(s, a, 120, operative(s, B), "kinetic");
  assert.equal(ps.charges, 1, "100 after Plating: the charge is complete");
});

test("rch.damage_taken price: the rate follows the Integrity the build can lose", () => {
  const base = ratePerMinute({ block: "rch.damage_taken", amount: 300 });
  assert.ok(near(ratePerMinute({ block: "rch.damage_taken", amount: 300 }, { integrity: 4 }), base * 2, 0.01));
});

test("rch.distance resolver: metres walked on its own feet; a dash does not count", () => {
  const s = duel(8);
  equip(s, A, [fedBy({ block: "rch.distance", metres: 10 }) as never, active("dash", [{ block: "mob.dash", distance: 8 }])], {}, false);
  const ps = programState(s, A, "p");
  send(s, A, { type: "move", x: 48, y: 17 });
  run(s, 3 + 36);
  assert.ok(near(ps.fill, 0.6, 0.03), `6 m at 5 m/s: ${ps.fill}`);
  send(s, A, { type: "stop" });
  run(s, 6);
  const before = ps.fill;
  programState(s, A, "dash").charges = 1;
  cast(s, A, "dash", { x: 20, y: 17 }, 12);
  assert.equal(ps.fill, before, "the dash moved it 8 m and counted for nothing");
});

test("rch.distance price: the rate follows the purchased speed", () => {
  const base = ratePerMinute({ block: "rch.distance", metres: 50 });
  assert.ok(near(base, (5 * 60 * 0.8) / 50, 0.01));
  assert.ok(ratePerMinute({ block: "rch.distance", metres: 50 }, { mobility: 4 }) > base * 1.15);
});

test("rch.still resolver: seconds without moving; moving stops the clock", () => {
  const s = duel(8);
  equip(s, A, [fedBy({ block: "rch.still", seconds: 2 }) as never], {}, false);
  const ps = programState(s, A, "p");
  run(s, 30);
  assert.ok(near(ps.fill, 0.5, 0.02));
  send(s, A, { type: "move", x: 46, y: 17 });
  run(s, 3);
  const fill = ps.fill;
  run(s, 20);
  assert.ok(near(ps.fill, fill, 0.02), "no progress while walking");
});

test("rch.still price: standing still is dangerous and deniable, so it is cheap", () => {
  assert.ok(near(ratePerMinute({ block: "rch.still", seconds: 6 }), 10 * 0.45, 0.01));
});

test("rch.cover resolver: seconds spent inside a cover patch", () => {
  const s = duel(8);
  const a = operative(s, A);
  equip(s, A, [fedBy({ block: "rch.cover", seconds: 2 }) as never], {}, false);
  const ps = programState(s, A, "p");
  run(s, 30);
  assert.equal(ps.fill, 0, "in the open");
  place(s, a, 40, 24);
  run(s, 30);
  assert.ok(near(ps.fill, 0.5, 0.02), "in cover");
});

test("rch.cover price: cover is scarce, so the source is the cheapest of the timed ones", () => {
  assert.ok(ratePerMinute({ block: "rch.cover", seconds: 6 }) < ratePerMinute({ block: "rch.still", seconds: 6 }));
});

const DISC = (count: number, seconds = 20): unknown => ({
  id: "p",
  root: {
    block: "act.active",
    charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds }, { block: "rch.catch", count }] },
    do: [{ block: "del.line", range: 8, width: 1, speed: 20, hit: { block: "hit.return" }, onHit: [HIT_50] }],
  },
});

test("rch.catch resolver: catching the own returning shot recharges; a shot whose owner died is lost", () => {
  const s = duel(6);
  equip(s, A, [DISC(2) as never]);
  const ps = programState(s, A, "p");
  cast(s, A, "p", { x: 60, y: 17 }, 40);
  assert.ok(ps.fill >= 0.5 && ps.fill < 0.6, `half a charge from the catch, a little from time: ${ps.fill}`);
  recharge(s, A);
  cast(s, A, "p", { x: 60, y: 17 }, 5);
  hit(s, operative(s, A), 9999, operative(s, B));
  run(s, 40);
  assert.ok(ps.fill < 0.1, "no catch");
  assert.equal(s.world.entities.filter((e) => e.kind === "projectile").length, 0);
  assert.match(errorsOf(fedBy({ block: "rch.catch" })).join("\n"), /never gets its first charge|no returning shot/);
});

test("rch.catch price: catching feeds on the Program's own uses and raises its rate, up to one use per round trip", () => {
  const plain = price([{ id: "p", root: { ...(DISC(1) as { root: Record<string, unknown> }).root, charges: { block: "act.charges", sources: [{ block: "rch.time", seconds: 20 }] } } }]).programs[0].usesPerMinute;
  const two = price([DISC(2)]).programs[0].usesPerMinute;
  const one = price([DISC(1)]).programs[0].usesPerMinute;
  assert.equal(plain, 3);
  assert.ok(near(two, 3 / (1 - 0.4), 0.01), "every use brings back 0.8 / 2 of a charge");
  // Count 1: 0.8 of a charge per use; five times the rate, still far below the cap of one use per round trip.
  assert.ok(near(one, 15, 0.01) && one < 60 / (2 * 8 / 20 + 0.1));
});

// ---- triggers ---------------------------------------------------------------------------------------------------

const ON_HIT = (extra: Record<string, unknown> = {}, effects: unknown[] = [{ block: "dmg.direct", amount: 20, type: "override" }], proc = 0): unknown => ({
  id: "spark",
  proc,
  root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", effects, ...extra } },
});

test("trg.on_attack_hit resolver: fires when a basic attack lands, on every n-th hit if asked, without any dice", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [ON_HIT({ every: 3 }) as never]);
  let procs = 0;
  for (let i = 0; i < 9; i++) {
    hit(s, b, 1, a);
    procs += runLog(s, 2).filter((e) => e.type === "damage" && e.instance.programId === "spark").length;
  }
  assert.equal(procs, 3, "exactly every third hit");
  // The effect resolves in the Program phase of the tick after the hit, as a Daemon's damage.
  hit(s, b, 1, a);
  hit(s, b, 1, a);
  hit(s, b, 1, a);
  const log = runLog(s, 2).filter((e) => e.type === "damage" && e.instance.programId === "spark");
  assert.equal(log.length, 1);
  assert.equal(log[0].type === "damage" && log[0].instance.sourceKind, "daemon");
});

test("trg.on_attack_hit resolver: Program hits trigger it in proportion to their proc coefficient; a self-trigger needs a finite chain", () => {
  const s = duel(5);
  const b = operative(s, B);
  const spark = ON_HIT();
  const zap = (proc: number): unknown => ({ ...(targeted("zap", [{ block: "dmg.direct", amount: 1, type: "override" }]) as object), proc });
  const procs = (proc: number, casts: number): number => {
    equip(s, A, [spark as never, zap(proc) as never]);
    let n = 0;
    for (let i = 0; i < casts; i++) {
      recharge(s, A);
      n += cast(s, A, "zap", { target: b }, 2).log.filter((e) => e.type === "damage" && e.instance.programId === "spark").length;
    }
    return n;
  };
  assert.equal(procs(0, 4), 0, "proc 0: never");
  assert.equal(procs(1, 4), 4, "proc 1: every hit");
  assert.equal(procs(0.5, 6), 3, "proc 0.5: every second hit, exactly");
  // A Daemon whose own damage carries a proc coefficient can trigger itself. The cycle is a matter of the
  // build, so it is the transaction that refuses it.
  const loop = ON_HIT({}, undefined, 1);
  assert.deepEqual(errorsOf(loop), [], "the Program alone is well-formed");
  const s2 = scene();
  const q = commitBuild(s2.ctx, s2.world, A, { augments: {}, programs: [loop] });
  assert.equal(q.reason, "invalidProgram");
  assert.match(q.errors.join("\n"), /can trigger itself.*finite "chain" count/);
  // With chain 2 it is legal and re-enters exactly twice per causal chain.
  const s3 = duel(5);
  equip(s3, A, [ON_HIT({ chain: 2 }, undefined, 1) as never]);
  hit(s3, operative(s3, B), 1, operative(s3, A));
  const chained = runLog(s3, 10).filter((e) => e.type === "damage" && e.instance.programId === "spark");
  assert.equal(chained.length, 3, "the first firing and two re-entries, then the chain ends");
});

test("trg.on_attack_hit price: follows the purchased fire rate; Program hits with a proc coefficient cost extra", () => {
  const base = total([ON_HIT()]);
  assert.ok(total([ON_HIT()], { fireRate: 10 }) - total([], { fireRate: 10 }) > base * 1.8, "twice the attacks, twice the Daemon");
  assert.ok(total([ON_HIT({ every: 3 })]) < base * 0.5);
  const zap = (proc: number): unknown => ({ ...(targeted("zap", [HIT_50]) as object), proc });
  // Compared before the burst term: both Programs deal damage on Operatives, and the burst term reads their sum
  // squared, so together they cost more than apart whatever the proc coefficient.
  const apartOne = withoutBurst([ON_HIT()]) + withoutBurst([zap(1)]);
  const apartZero = withoutBurst([ON_HIT()]) + withoutBurst([zap(0)]);
  assert.ok(withoutBurst([ON_HIT(), zap(1)]) > apartOne + 20, "on-hit synergy");
  assert.ok(Math.abs(withoutBurst([ON_HIT(), zap(0)]) - apartZero) <= 1, "proc 0: no synergy, no extra");
});

test("trg.periodic resolver: fires on its interval while the owner lives", () => {
  const s = duel(5);
  const b = operative(s, B);
  const pulse = { id: "pulse", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 1, effects: [{ block: "del.nova", radius: 8, effects: [{ block: "dmg.direct", amount: 10, type: "override" }] }] } } };
  equip(s, A, [pulse]);
  assert.equal(totalDamage(runLog(s, 95), b), 30, "three pulses in three seconds");
  hit(s, operative(s, A), 9999, b);
  assert.equal(totalDamage(runLog(s, 90), b), 0, "not while dead");
  assert.match(errorsOf({ id: "x", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 1, effects: [{ block: "del.line", range: 5, width: 1, speed: 10, onHit: [HIT_50] }] } } }).join("\n"), /needs an aim/);
});

test("trg.periodic price: a shorter interval costs more", () => {
  const pulse = (seconds: number): unknown => ({ id: "pulse", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds, effects: [{ block: "del.nova", radius: 4, effects: [HIT_50] }] } } });
  // Twice the pulses, twice the plain value; the burst term on top grows with the square of the damage per fight.
  assert.ok(near(withoutBurst([pulse(2)]) / withoutBurst([pulse(4)]), 2, 0.05));
  assert.ok(total([pulse(2)]) > 2 * total([pulse(4)]));
});

// ---- stacks -----------------------------------------------------------------------------------------------------

test("stk.stack resolver: stacks add up, decay, reach a threshold, and can be consumed by another Program", () => {
  const s = duel(5);
  const b = operative(s, B);
  const mark = targeted("mark", [{ block: "stk.stack", key: "bolt", seconds: 3, threshold: 3, onThreshold: [{ block: "dmg.direct", amount: 100, type: "override" }] }]);
  const spear = targeted("spear", [{ block: "stk.stack", key: "spear", seconds: 3, max: 5 }]);
  const rend = targeted("rend", [{ block: "stk.stack", key: "spear", op: "consume", max: 3, onConsume: [{ block: "dmg.direct", amount: { flat: 10, perStack: 20 }, type: "override" }] }]);
  equip(s, A, [mark, spear, rend]);
  const use = (id: string): number => {
    recharge(s, A);
    return totalDamage(cast(s, A, id, { target: b }).log, b);
  };
  assert.deepEqual([use("mark"), use("mark"), use("mark")], [0, 0, 100], "the third stack reaches the threshold");
  assert.equal(b.statusCount, 0, "and the stacks are consumed");
  use("mark");
  run(s, 100);
  assert.equal(use("mark"), 0);
  assert.equal(use("mark"), 0, "the first stack had decayed: this was the second, not the third");
  assert.equal(use("rend"), 0, "nothing to consume: nothing happens");
  for (let i = 0; i < 5; i++) use("spear");
  assert.equal(use("rend"), 10 + 3 * 20, "five spears, but the consumer cashes in at most three");
  assert.equal(use("rend"), 0, "they are gone");
});

test("stk.stack price: a threshold divides the price by the hits it takes; a consumer pays for its cap", () => {
  const payoff = { block: "dmg.direct", amount: 100, type: "override" };
  // Compared before the burst term, which grows with the square of the damage per fight.
  const at = (threshold: number): number => withoutBurst([targeted("m", [{ block: "stk.stack", key: "k", threshold, onThreshold: [payoff] }])]);
  assert.ok(near(at(3) / at(1), 1 / 3, 0.03), "a third of the hits pay off");
  const rend = (max: number): number => total([targeted("r", [{ block: "stk.stack", key: "k", op: "consume", max, onConsume: [{ block: "dmg.direct", amount: { perStack: 20 }, type: "override" }] }])]);
  assert.ok(rend(2) < rend(4) && rend(4) < rend(20), "a higher cap costs more");
});

test("cd.reduce resolver: adds a share of a charge or seconds of time recharge to the Programs in scope", () => {
  const s = duel(5);
  const b = operative(s, B);
  const slow = (id: string): unknown => ({ id, root: { block: "act.active", charges: { block: "act.charges", sources: [{ block: "rch.time", seconds: 100 }] }, do: [{ block: "del.target_enemy", range: 10, effects: [HIT_50] }] } });
  const tick = active("tick", [{ block: "del.target_enemy", range: 10, effects: [HIT_50, { block: "cd.reduce", scope: "others", seconds: 25 }, { block: "cd.reduce", scope: "self", fill: 0.5 }] }], {
    charges: { block: "act.charges", sources: [{ block: "rch.hit", count: 100 }] },
  });
  equip(s, A, [slow("big") as never, tick], {}, false);
  programState(s, A, "tick").charges = 1;
  cast(s, A, "tick", { target: b }, 1);
  assert.ok(near(programState(s, A, "big").fill, 0.25, 0.01), "25 of 100 seconds");
  assert.ok(near(programState(s, A, "tick").fill, 0.5, 0.001), "half a charge for itself (own hit never self-recharges rch.hit)");
});

test("cd.reduce price: worth the extra uses of the Programs it reaches", () => {
  const big = { id: "big", root: { block: "act.active", charges: { block: "act.charges", sources: [{ block: "rch.time", seconds: 60 }] }, do: [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 400 }] }] } };
  const poke = (reduce: boolean): unknown => targeted("poke", reduce ? [HIT_50, { block: "cd.reduce", scope: "others", seconds: 5 }] : [HIT_50]);
  const aloneExtra = total([poke(true)]) - total([poke(false)]);
  const pairedExtra = total([big, poke(true)]) - total([big, poke(false)]);
  assert.ok(aloneExtra > 0, "alone it still pays its baseline fee (accelerates innate Uplink)");
  assert.ok(pairedExtra > aloneExtra + 50, "next to a strong Program it pays cross-Program synergy on top");
});

// ---- conditions -------------------------------------------------------------------------------------------------

test("cnd.hp resolver: checked when it resolves, on the target or on the owner", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  const finisher = targeted("fin", [{ block: "cnd.hp", below: 0.5, then: [{ block: "dmg.direct", amount: 100, type: "override" }], else: [{ block: "dmg.direct", amount: 10, type: "override" }] }]);
  const rage = targeted("rage", [{ block: "cnd.hp", who: "self", below: 0.3, then: [{ block: "dmg.direct", amount: 77, type: "override" }] }]);
  equip(s, A, [finisher, rage]);
  assert.equal(totalDamage(cast(s, A, "fin", { target: b }).log, b), 10);
  b.hp = 290;
  recharge(s, A);
  assert.equal(totalDamage(cast(s, A, "fin", { target: b }).log, b), 100);
  assert.equal(totalDamage(cast(s, A, "rage", { target: b }).log, b), 0);
  a.hp = 100;
  recharge(s, A);
  assert.equal(totalDamage(cast(s, A, "rage", { target: b }).log, b), 77);
  assert.match(errorsOf(targeted("x", [{ block: "cnd.hp", then: [HIT_50] }])).join("\n"), /exactly one of "below" and "above"/);
});

test("cnd.hp price: a hit kept for a low target pays the threshold plus the execute share of the rest", () => {
  // Compared before the burst term and excluding the per-Program base fee (25).
  const always = withoutBurst([targeted("z", [{ block: "dmg.direct", amount: 100 }])]) - 25;
  const low = withoutBurst([targeted("z", [{ block: "cnd.hp", below: 0.3, then: [{ block: "dmg.direct", amount: 100 }] }])]) - 25;
  const lower = withoutBurst([targeted("z", [{ block: "cnd.hp", below: 0.25, then: [{ block: "dmg.direct", amount: 100 }] }])]) - 25;
  // Balance round 3: perfect play waits for the threshold, and what lands then decides a kill.
  const execute = DEFAULT_PRICING.coefficients.executeShare.value;
  assert.ok(near(low / always, 0.3 + execute * 0.7, 0.03), `${low} against ${always}`);
  assert.ok(lower < low && low < always, "a step of the threshold still moves the price");
  // The owner's own Integrity is no execute: the condition holds as seldom as it says.
  const self = withoutBurst([targeted("z", [{ block: "cnd.hp", who: "self", below: 0.3, then: [{ block: "dmg.direct", amount: 100 }] }])]) - 25;
  assert.ok(near(self / always, 0.3, 0.03), `${self} against ${always}`);
});

test("cnd.time_in_state resolver: true after the owner has gone undamaged, stood still or sat in cover for long enough", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  const calm = (state: string): unknown =>
    targeted(state.toLowerCase(), [{ block: "cnd.time_in_state", state, seconds: 2, then: [{ block: "dmg.direct", amount: 100, type: "override" }], else: [{ block: "dmg.direct", amount: 1, type: "override" }] }]);
  equip(s, A, [calm("undamaged") as never, calm("still") as never]);
  run(s, 70);
  assert.equal(totalDamage(cast(s, A, "undamaged", { target: b }).log, b), 100);
  assert.equal(totalDamage(cast(s, A, "still", { target: b }).log, b), 100);
  hit(s, a, 5, b);
  place(s, a, 37, 17);
  send(s, A, { type: "move", x: 36, y: 17 });
  run(s, 12);
  recharge(s, A);
  assert.equal(totalDamage(cast(s, A, "undamaged", { target: b }).log, b), 1, "hurt a moment ago");
  assert.equal(totalDamage(cast(s, A, "still", { target: b }).log, b), 1, "walked a moment ago");
});

test("cnd.time_in_state price: priced by how often the state holds", () => {
  const p = (state: string): number => total([targeted("z", [{ block: "cnd.time_in_state", state, seconds: 2, then: [{ block: "dmg.direct", amount: 200 }] }])]);
  assert.ok(p("undamaged") > p("still") && p("still") > p("inCover"));
});

// ---- world objects ----------------------------------------------------------------------------------------------

test("wld.zone resolver: pulses on the units inside for its lifetime; as an aura it follows its owner", () => {
  const s = duel(8);
  const a = operative(s, A);
  const b = operative(s, B);
  const pool = active("pool", [{ block: "del.circle", range: 10, radius: 1, atPoint: [{ block: "wld.zone", radius: 2, seconds: 2, interval: 0.5, effects: [{ block: "dmg.direct", amount: 10, type: "override" }] }] }]);
  const aura = active("aura", [{ block: "wld.zone", radius: 3, seconds: 4, interval: 0.5, follow: true, effects: [{ block: "dmg.direct", amount: 5, type: "override" }] }]);
  equip(s, A, [pool, aura]);
  const c = cast(s, A, "pool", { x: 44, y: 17 }, 100);
  assert.equal(totalDamage(c.log, b), 40, "pulses at 0, 0.5, 1.0 and 1.5 s; the zone is gone at 2 s");
  assert.equal(s.world.entities.filter((e) => e.kind === "zone").length, 0);
  // The aura is cast 8 m away and carried to the target.
  assert.equal(totalDamage(cast(s, A, "aura", {}, 2).log, b), 0, "out of reach at first");
  place(s, a, 42, 17);
  assert.ok(totalDamage(runLog(s, 30), b) >= 10, "it came with its owner");
  hit(s, a, 9999, b);
  run(s, 2);
  assert.equal(s.world.entities.filter((e) => e.kind === "zone").length, 0, "an aura ends with its owner");
});

test("wld.zone price: what a unit can walk out of is priced for the time it needs to do so; the ground it takes is priced on its own", () => {
  const zone = (o: Record<string, unknown>, opts: { balance?: Record<string, unknown> } = {}): ReturnType<typeof price> =>
    price(
      [
        active("z", [
          { block: "del.circle", range: 10, radius: 1, atPoint: [{ block: "wld.zone", radius: 3, seconds: 4, interval: 0.5, affects: ["operative"], effects: [{ block: "dmg.direct", amount: 10 }], ...o }] },
        ]),
      ],
      {},
      opts,
    );
  const value = (b: ReturnType<typeof price>): number => termCredits(b, "value");
  const waves = (b: ReturnType<typeof price>): number => termCredits(b, "on Drones and camps");
  const ground = (b: ReturnType<typeof price>): number => termCredits(b, "ground denied to Operatives");
  // The pulses on Operatives: a unit walks out, so twice the lifetime is far from twice their value.
  assert.ok(value(zone({ seconds: 8 })) < value(zone({})) * 1.6, "against Operatives twice the lifetime is far from twice the pulses' value");
  // The place the zone takes from whoever leaves grows with the lifetime (balance round 1).
  assert.ok(ground(zone({})) > 0 && ground(zone({ seconds: 8 })) >= 2 * ground(zone({})), "the ground grows with the lifetime");
  assert.ok(zone({ radius: 6 }).total > zone({}).total, "a larger zone takes longer to leave");
  // Drones do not walk out: on a wave the zone pulses for its whole lifetime, so that part doubles with it.
  const both = { affects: ["operative", "drone"] };
  assert.ok(near(waves(zone({ ...both, seconds: 8 })), 2 * waves(zone(both))), "on waves the part doubles with the lifetime");
  // As shipped one pulse deals one Drone's worth on a wave (areaDroneHits 1); with the wave rules off it is priced
  // for the Drones its area covers.
  const rulesOff = { balance: { waveRules: { areaDroneHits: 0 } } };
  assert.ok(waves(zone(both, rulesOff)) > waves(zone(both)) * 1.5, `${waves(zone(both, rulesOff))} against ${waves(zone(both))}`);
  const aura = total([active("z", [{ block: "wld.zone", radius: 3, seconds: 4, interval: 0.5, follow: true, effects: [{ block: "dmg.direct", amount: 10 }] }])]);
  assert.ok(aura > 100);
});

test("wld.trap resolver: armed after a moment, goes off on the first enemy that touches it; the oldest goes when there are too many", () => {
  const s = duel(8);
  const b = operative(s, B);
  const mine = active("mine", [{ block: "wld.trap", range: 12, radius: 1.5, arm: 1, seconds: 60, revealRange: 3, maxActive: 2, onTrigger: [{ block: "dmg.direct", amount: 80, type: "override" }] }]);
  equip(s, A, [mine]);
  place(s, b, 60, 17);
  cast(s, A, "mine", { x: 42, y: 17 }, 3);
  const trap = s.world.entities.find((e) => e.kind === "zone" && e.subtype === "trap");
  assert.ok(trap && near(trap.x, 42) && near(trap.y, 17));
  place(s, b, 47, 17);
  run(s, 2);
  assert.ok(!seenByTeam(trap, 1), "5 m away: hidden beyond its reveal range of 3 m");
  place(s, b, 44.5, 17);
  run(s, 2);
  assert.ok(seenByTeam(trap, 1), "2.5 m away: seen");
  place(s, b, 42.5, 17);
  assert.equal(totalDamage(runLog(s, 10), b), 0, "not armed yet");
  assert.equal(totalDamage(runLog(s, 30), b), 80, "armed after a second: it goes off");
  assert.equal(s.world.entities.filter((e) => e.kind === "zone").length, 0);
  place(s, b, 60, 17);
  for (const x of [40, 42, 44]) {
    recharge(s, A);
    cast(s, A, "mine", { x, y: 17 }, 1);
  }
  const live = s.world.entities.filter((e) => e.kind === "zone").map((e) => e.x);
  assert.deepEqual(live, [42, 44], "the oldest of three was replaced");
});

test("wld.trap price: a hidden trap costs more than a visible one, both less than the direct effect", () => {
  const trap = (revealRange: number): number => total([active("z", [{ block: "wld.trap", radius: 1.5, revealRange, onTrigger: [{ block: "dmg.direct", amount: 100 }] }])]);
  const direct = total([targeted("z", [{ block: "dmg.direct", amount: 100 }], 5)]);
  assert.ok(trap(0) < trap(3) && trap(3) < direct);
});

test("stk.stack onAdd + perStack: ramps fire rate on self and shreds plating on target, priced by cap and perStack", () => {
  const ramp = (max = 5, perStack = 0.1) => ({
    id: "ramp",
    root: {
      block: "act.passive",
      trigger: {
        block: "trg.on_attack_hit",
        affects: ["operative", "drone", "neutral"],
        effects: [
          {
            block: "stk.stack",
            key: "tempo",
            on: "self",
            op: "add",
            add: 1,
            max,
            seconds: 4,
            onAdd: [{ block: "st.buff", stat: "fireRate", amount: 0, perStack, seconds: 4 }],
          },
        ],
      },
    },
  });
  const shred = (max = 5, perStack = 6) => ({
    id: "shred",
    root: {
      block: "act.passive",
      trigger: {
        block: "trg.on_attack_hit",
        affects: ["operative", "drone", "neutral"],
        effects: [
          {
            block: "stk.stack",
            key: "crack",
            on: "target",
            op: "add",
            add: 1,
            max,
            seconds: 4,
            onAdd: [{ block: "st.debuff", stat: "plating", amount: 0, perStack, seconds: 4 }],
          },
        ],
      },
    },
  });
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [ramp(4, 0.25), shred(4, 5)]);
  const baseCd = a.atkCooldown;
  const basePlating = b.plating;
  for (let i = 0; i < 4; i++) {
    hit(s, b, 1, a);
    run(s, 2);
  }
  // 4 stacks * 0.25 = +1.0 aps -> 2.0 aps -> 15 ticks cooldown (down from 30).
  assert.equal(a.atkCooldown, 15, `expected 15 tick cooldown from 2.0 aps, got ${a.atkCooldown} (base ${baseCd})`);
  // 4 stacks * 5 = -20 plating (from 20 down to 0).
  assert.equal(b.plating, basePlating - 20, `expected plating ${basePlating - 20}, got ${b.plating}`);
  // Pricing grows with cap and perStack.
  assert.ok(total([ramp(6, 0.1)]) > total([ramp(3, 0.1)]), "higher ramp cap costs more");
  assert.ok(total([ramp(5, 0.15)]) > total([ramp(5, 0.08)]), "larger perStack buff costs more");
  assert.ok(total([shred(6, 6)]) > total([shred(3, 6)]), "higher shred cap costs more");
  assert.ok(total([shred(5, 10)]) > total([shred(5, 4)]), "larger perStack shred costs more");
});

test("amount scaling: plating and firewall parts resolve from live stats and price with their Augments", () => {
  const slam = targeted("slam", [{ block: "dmg.direct", type: "override", amount: { flat: 10, plating: 1, firewall: 0.5 } }]);
  const s = duel(5);
  const b = operative(s, B);
  equip(s, A, [slam]);
  b.baseRegen = 0;
  b.regen = 0;
  // Regulation stats: 20 plating, 20 firewall -> 10 + 20 + 10 = 40 Override damage.
  const b0 = b.hp;
  assert.equal(cast(s, A, "slam", { target: b }).reason, null);
  run(s, 2);
  assert.ok(near(b0 - b.hp, 40, 1e-4), `expected 40, dealt ${b0 - b.hp}`);
  // Price synergy with Plating and Firewall Augments.
  const crossP = total([slam], { plating: 5 }) - total([], { plating: 5 }) - total([slam]);
  const crossF = total([slam], { firewall: 5 }) - total([], { firewall: 5 }) - total([slam]);
  assert.ok(crossP > 30 && crossF > 15, `cross terms: plating ${crossP}, firewall ${crossF}`);
});
