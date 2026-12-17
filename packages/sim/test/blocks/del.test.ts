// Delivery blocks and hit rules: del.self, del.target_enemy, del.target_ally, del.line, del.line_area, del.cone,
// del.circle, del.nova, del.attack, del.delay, del.global, hit.first, hit.pierce, hit.return.
import assert from "node:assert/strict";
import { test } from "node:test";
import { DEFAULT_PRICING, createDrone, safeDistance } from "../../src/index.ts";
import type { Entity } from "../../src/index.ts";
import { operative, orderAttack, place } from "../helpers.ts";
import type { Scene } from "../helpers.ts";
import { A, B, HIT_50, active, cast, duel, equip, errorsOf, price, programState, recharge, runLog, targeted, termCredits, total, totalDamage, withoutBurst } from "../programs.ts";

const k = (name: string): number => DEFAULT_PRICING.coefficients[name].value;

function drone(s: Scene, team: 0 | 1, x: number, y: number): Entity {
  const d = createDrone(s.ctx, s.world, team, 0, "melee", x, y);
  // Pinned: these Drones are targets, not actors.
  d.baseSpeed = 0;
  d.speed = 0;
  d.atkDamage = 0;
  d.baseAtkDamage = 0;
  place(s, d, x, y);
  return d;
}

function line(extra: Record<string, unknown> = {}, onHit: unknown[] = [HIT_50]): unknown {
  return { block: "del.line", range: 12, width: 1, speed: 30, onHit, ...extra };
}

// ---- del.self ---------------------------------------------------------------------------------------------------

test("del.self resolver: a hostile effect lands on the owner by choice, and only there", () => {
  const s = duel();
  const a = operative(s, A);
  equip(s, A, [active("brace", [{ block: "del.self", effects: [{ block: "cc.slow", pct: 0.5, seconds: 2 }] }])]);
  assert.equal(cast(s, A, "brace", {}, 1).reason, null);
  assert.equal(a.speed, (5 / 30) * 0.5, "self-slowed");
  assert.equal(operative(s, B).speed, 5 / 30);
});

test("del.self price: a self-inflicted drawback lowers the price, within its cap", () => {
  const plain = targeted("zap", [HIT_50]);
  const braced = active("zap", [{ block: "del.target_enemy", range: 10, effects: [HIT_50] }, { block: "del.self", effects: [{ block: "cc.slow", pct: 0.5, seconds: 2 }] }]);
  const rooted = active("zap", [{ block: "del.target_enemy", range: 10, effects: [HIT_50] }, { block: "del.self", effects: [{ block: "cc.stun", seconds: 5 }] }]);
  assert.ok(total([braced]) < total([plain]));
  assert.ok(total([rooted]) >= total([plain]) * 0.6 - 1, "no drawback pays for more than 40 % of a Program");
});

// ---- del.target_enemy -------------------------------------------------------------------------------------------

test("del.target_enemy resolver: lands at once on the named enemy; range, side and sight are checked at the command", () => {
  const s = duel(8);
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [targeted("zap", [HIT_50], 10)]);
  const c = cast(s, A, "zap", { target: b });
  assert.equal(c.reason, null);
  assert.equal(totalDamage(c.log, b), 50, "in the tick the command is applied");
  recharge(s, A);
  assert.equal(cast(s, A, "zap", { target: operative(s, 1) }).reason, "wrongSide", "no friendly fire by targeting");
  assert.equal(cast(s, A, "zap").reason, "needsTarget");
  place(s, b, 36 + 11, 17);
  assert.equal(cast(s, A, "zap", { target: b }).reason, "outOfRange", "10 m from centre to edge: 11 m is out, 10.4 m is in");
  place(s, b, 36 + 10.4, 17);
  assert.equal(cast(s, A, "zap", { target: b }).reason, null);
  recharge(s, A);
  // In the cover patch the enemy is not visible: the handle is refused as if it did not exist.
  place(s, b, 40, 24);
  place(s, a, 36, 20);
  assert.equal(cast(s, A, "zap", { target: b }).reason, "notVisible");
});

test("del.target_enemy resolver: with a wind-up the target cannot walk out of range; with a speed a homing shot carries the effect", () => {
  const s = duel(8);
  const b = operative(s, B);
  equip(s, A, [targeted("slow", [HIT_50], 10, { castTime: 0.5 }), active("bolt", [{ block: "del.target_enemy", range: 10, speed: 10, effects: [HIT_50] }])]);
  cast(s, A, "slow", { target: b });
  place(s, b, 60, 17);
  assert.equal(totalDamage(runLog(s, 20), b), 50, "once cast it cannot be missed by walking");
  place(s, b, 44, 17);
  const c = cast(s, A, "bolt", { target: b }, 10);
  assert.equal(totalDamage(c.log, b), 0, "8 m at 10 m/s takes most of a second");
  assert.equal(totalDamage(runLog(s, 20), b), 50);
});

test("del.target_enemy price: longer range costs more; targeted is the limiting case of a skillshot", () => {
  assert.ok(total([targeted("zap", [HIT_50], 16)]) > total([targeted("zap", [HIT_50], 8)]));
  const shotDef = (speed: number): unknown => active("zap", [{ block: "del.line", range: 8, width: 1, speed, affects: ["operative"], onHit: [HIT_50] }]);
  const aimedDef = active("zap", [{ block: "del.target_enemy", range: 8, affects: ["operative"], effects: [HIT_50] }]);
  const shot = (speed: number): number => total([shotDef(speed)]);
  assert.ok(shot(10) < shot(20) && shot(20) <= shot(80), "a faster shot is harder to dodge and costs more");
  // A shot that cannot be dodged anywhere in its range is as reliable as a targeted cast; targeted still costs
  // its premium on top (no aim, no line of fire). Compared before the burst term, which a larger hit would add on
  // top of either.
  // A fast shot approaches targeted reliability; targeted still pays its premium (and line width/speed add small
  // monotonic ease factors beyond the dodge threshold).
  const plainShot = withoutBurst([shotDef(80)]) - 25;
  const plainAimed = withoutBurst([aimedDef]) - 25;
  assert.ok(plainAimed > plainShot * 0.8 && shot(80) > shot(20), `${plainShot} against ${plainAimed}`);
});

// ---- del.target_ally --------------------------------------------------------------------------------------------

test("del.target_ally resolver: lands on the named ally, on the owner without a target, never on an enemy", () => {
  const s = duel();
  const a = operative(s, A);
  const mate = operative(s, 1);
  place(s, mate, 34, 15);
  equip(s, A, [active("mend", [{ block: "del.target_ally", range: 8, effects: [{ block: "def.heal", amount: 100 }] }])]);
  a.hp = 300;
  mate.hp = 300;
  assert.equal(cast(s, A, "mend", { target: mate }).reason, null);
  assert.ok(mate.hp > 399 && a.hp < 310);
  recharge(s, A);
  assert.equal(cast(s, A, "mend").reason, null, "no target: the owner");
  assert.ok(a.hp > 399);
  recharge(s, A);
  assert.equal(cast(s, A, "mend", { target: operative(s, B) }).reason, "wrongSide");
});

test("del.target_ally price: a heal that can be given to allies costs more than the same heal on oneself", () => {
  const self = active("mend", [{ block: "def.heal", amount: 100 }]);
  const ally = active("mend", [{ block: "del.target_ally", range: 8, effects: [{ block: "def.heal", amount: 100 }] }]);
  assert.ok(total([ally]) > total([self]));
});

// ---- del.line ---------------------------------------------------------------------------------------------------

test("del.line resolver: the shot travels at its speed, hits what its width touches and stops at the first unit", () => {
  const s = duel(9);
  const b = operative(s, B);
  const front = drone(s, 1, 41, 17.6);
  const off = drone(s, 1, 40, 19);
  equip(s, A, [active("shot", [line()])]);
  const c = cast(s, A, "shot", { x: 60, y: 17 }, 0);
  assert.equal(c.reason, null);
  const shot = s.world.entities.find((e) => e.kind === "projectile" && e.obj !== null);
  assert.ok(shot, "a shot is in flight");
  assert.equal(shot.x, 36, "launched in the Program phase of the cast tick; it flies from the next tick on");
  runLog(s, 2);
  assert.equal(shot.x, 38, "30 m/s is one metre per tick");
  const log = runLog(s, 20);
  // Width 1: half a metre plus the Drone's 0.4 m radius reaches 0.6 m off the path, not 2 m.
  assert.equal(totalDamage(log, front), 50, "the Drone in front is hit");
  assert.equal(totalDamage(log, off), 0, "the one beside the path is not");
  assert.equal(totalDamage(log, b), 0, "the shot stopped at the first unit");
  assert.equal(s.world.entities.filter((e) => e.kind === "projectile").length, 0);
});

test("del.line resolver: walls stop a shot, the range ends it, and onEnd runs where it ended", () => {
  const s = duel(9);
  const b = operative(s, B);
  const boom = { block: "del.nova", radius: 2, effects: [{ block: "dmg.direct", amount: 7, type: "override" }] };
  equip(s, A, [active("shot", [line({ range: 6, onEnd: [boom] }, [])]), active("up", [line({ range: 30 })])]);
  // Range 6: it ends 3 m short of the target at 9 m; the blast of 2 m does not reach.
  assert.equal(totalDamage(cast(s, A, "shot", { x: 60, y: 17 }, 20).log, b), 0);
  place(s, b, 36 + 7, 17);
  recharge(s, A);
  assert.equal(totalDamage(cast(s, A, "shot", { x: 60, y: 17 }, 20).log, b), 7, "now the end point is 1 m away");
  // At x = 40 a wall separates the lane (down to y = 14) from the alley (y = 6).
  place(s, operative(s, A), 40, 17);
  place(s, b, 40, 6);
  assert.equal(totalDamage(cast(s, A, "up", { x: 40, y: 0 }, 40).log, b), 0, "a wall stops the shot");
  // Through the opening at x = 34 the same shot arrives.
  place(s, operative(s, A), 34, 17);
  place(s, b, 34, 6);
  recharge(s, A);
  assert.equal(totalDamage(cast(s, A, "up", { x: 34, y: 0 }, 40).log, b), 50);
});

test("del.line price: the safe distance of the reference model decides the price", () => {
  // Reference: target radius 0.5 m, speed 5 m/s, reaction 0.2 s (two command windows of 0.1 s).
  assert.ok(Math.abs(safeDistance(20, 1.2, 0.25, 0.5, 5, 0.2) - 3.4) < 1e-9);
  assert.equal(safeDistance(10, 1, 1, 0.5, 5, 0.2), 0, "a long wind-up leaves nothing that cannot be dodged");
  const shot = (o: Record<string, unknown>): number => total([active("s", [{ block: "del.line", range: 12, width: 1, speed: 20, affects: ["operative"], onHit: [HIT_50], ...o }])]);
  assert.ok(shot({ width: 2 }) > shot({}), "wider costs more");
  assert.ok(shot({ speed: 40 }) > shot({}), "faster costs more");
  assert.ok(total([active("s", [{ block: "del.line", range: 12, width: 1, speed: 20, affects: ["operative"], onHit: [HIT_50] }], { castTime: 0.3 })]) < shot({}), "a wind-up costs less");
  // Fully dodgeable shots are worth the pressure share only (coefficient `pressure`) of an undodgeable one. (A
  // slow recharge, so that the wind-up does not also limit how often the Program can be used.) Compared before
  // the burst term, which grows with the square of the damage that arrives.
  const slow = { charges: { block: "act.charges", sources: [{ block: "rch.time", seconds: 20 }] } };
  const never = withoutBurst([active("s", [{ block: "del.line", range: 12, width: 0.2, speed: 5, affects: ["operative"], onHit: [HIT_50] }], { castTime: 1, ...slow })]) - 25;
  const always = withoutBurst([active("s", [{ block: "del.line", range: 12, width: 6, speed: 80, affects: ["operative"], onHit: [HIT_50] }], slow)]) - 25;
  assert.ok(never > 0 && never < always * k("pressure"), `fully dodgeable slow/narrow/windup shot sits below pressure share: ${never} / ${always}`);
});

// ---- hit rules --------------------------------------------------------------------------------------------------

test("hit.first resolver: which classes stop a shot is decided by what the line affects", () => {
  const s = duel(9);
  const b = operative(s, B);
  drone(s, 1, 40, 17);
  equip(s, A, [active("any", [line({ hit: { block: "hit.first" } })]), active("ops", [line({ affects: ["operative"] })])]);
  assert.equal(totalDamage(cast(s, A, "any", { x: 60, y: 17 }, 20).log, b), 0, "blocked by the Drone");
  assert.equal(totalDamage(cast(s, A, "ops", { x: 60, y: 17 }, 20).log, b), 50, "a shot that only Operatives stop flies through");
});

test("hit.first price: adding target classes never lowers price; damage that reaches Drones adds wave value", () => {
  // Invariant (Target classes): adding Drone/neutral classes to `affects` never lowers an effect's price.
  const stun = [{ block: "cc.stun", seconds: 1 }];
  const all = total([active("s", [line({}, stun)])]);
  const ops = total([active("s", [line({ affects: ["operative"] }, stun)])]);
  assert.ok(all >= ops, `${all} against ${ops}`);
  // Damage: base Operative value holds, and reaching Drones/camps adds positive wave value on top.
  const b = price([active("s", [line()])]);
  const only = price([active("s", [line({ affects: ["operative"] })])]);
  const onOps = b.programs[0].lines.find((l) => l.term === "value");
  const onWaves = b.programs[0].lines.find((l) => l.term === "on Drones and camps");
  assert.ok(onOps && onWaves && onWaves.credits > 0);
  assert.ok(b.total > only.total);
  assert.ok(!only.programs[0].lines.some((l) => l.term === "on Drones and camps"), "a shot that passes Drones has no such part");
});

test("hit.pierce resolver: hits up to its maximum along the path, each later unit with the falloff", () => {
  const s = duel(9);
  const b = operative(s, B);
  const d1 = drone(s, 1, 39, 17);
  const d2 = drone(s, 1, 41, 17);
  const d3 = drone(s, 1, 43, 17);
  equip(s, A, [active("lance", [line({ hit: { block: "hit.pierce", max: 3, falloff: 0.5 } })])]);
  const log = cast(s, A, "lance", { x: 60, y: 17 }, 20).log;
  assert.deepEqual([totalDamage(log, d1), totalDamage(log, d2), totalDamage(log, d3), totalDamage(log, b)], [50, 25, 12.5, 0], "nearest first, halved each time, stopped after three");
});

test("hit.pierce price: piercing costs extra, falloff takes some of it back; further Operatives only where the mode has them", () => {
  const prices = (teamSize: number): [number, number, number] => {
    const o = { teamSize };
    const first = total([active("s", [line()])], {}, o);
    const pierce = total([active("s", [line({ hit: { block: "hit.pierce", max: 5 } })])], {}, o);
    const weak = total([active("s", [line({ hit: { block: "hit.pierce", max: 5, falloff: 0.5 } })])], {}, o);
    return [first, pierce, weak];
  };
  // In a team of four the units behind the first count, and falloff takes part of them back.
  const [first, pierce, weak] = prices(4);
  assert.ok(pierce > first * 1.3, `${pierce} against ${first}`);
  assert.ok(weak < pierce && weak > first);
  // In a duel there is no second Operative behind the first: piercing still costs extra because nothing can
  // stand in its way, and falloff reduces wave-clear damage on further Drones in the lane (while an
  // Operative-only shot has no further units for falloff to act on).
  const [first1, pierce1, weak1] = prices(1);
  assert.ok(pierce1 > first1 && pierce1 < pierce, `${pierce1} against ${first1} and ${pierce}`);
  assert.ok(weak1 < pierce1 && weak1 > first1, `falloff cuts wave-clear in 1v1: ${weak1} between ${first1} and ${pierce1}`);
  const opOnlyPierce = total([active("s", [line({ affects: ["operative"], hit: { block: "hit.pierce", max: 5 } })])], {}, { teamSize: 1 });
  const opOnlyWeak = total([active("s", [line({ affects: ["operative"], hit: { block: "hit.pierce", max: 5, falloff: 0.5 } })])], {}, { teamSize: 1 });
  assert.equal(opOnlyWeak, opOnlyPierce);
});

test("hit.return resolver: the shot comes back to its owner, hits again on the way, and the catch recharges", () => {
  const s = duel(6);
  const b = operative(s, B);
  const disc = {
    id: "disc",
    root: {
      block: "act.active",
      charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 600 }, { block: "rch.catch", count: 1 }] },
      do: [line({ range: 10, hit: { block: "hit.return", max: 5, factor: 0.5 } })],
    },
  };
  equip(s, A, [disc]);
  const log = cast(s, A, "disc", { x: 60, y: 17 }, 40).log;
  assert.equal(totalDamage(log, b), 75, "50 on the way out, 25 on the way back");
  assert.equal(programState(s, A, "disc").charges, 1, "caught: the charge is back long before the 600 s");
  assert.match(errorsOf({ id: "x", root: { block: "act.active", charges: { block: "act.charges", sources: [{ block: "rch.catch" }] }, do: [line()] } }).join("\n"), /never gets its first charge/);
});

test("hit.return price: a returning shot costs more than a piercing one", () => {
  const pierce = total([active("s", [line({ hit: { block: "hit.pierce", max: 5 } })])]);
  const back = total([active("s", [line({ hit: { block: "hit.return", max: 5 } })])]);
  assert.ok(back > pierce);
});

// ---- instant areas ----------------------------------------------------------------------------------------------

test("del.line_area resolver: everything inside the rectangle is hit at once, nothing outside", () => {
  const s = duel(5);
  const b = operative(s, B);
  const inside = drone(s, 1, 39, 17.9);
  const beside = drone(s, 1, 39, 19.5);
  const beyond = drone(s, 1, 46, 17);
  const behind = drone(s, 1, 33, 17);
  equip(s, A, [active("slash", [{ block: "del.line_area", range: 7, width: 2, effects: [HIT_50] }])]);
  const log = cast(s, A, "slash", { x: 50, y: 17 }).log;
  assert.deepEqual([b, inside, beside, beyond, behind].map((u) => totalDamage(log, u)), [50, 50, 0, 0, 0]);
});

test("del.line_area price: instant without a wind-up costs most; every wind-up lowers the price", () => {
  const area = (castTime: number): number => total([active("s", [{ block: "del.line_area", range: 7, width: 2, affects: ["operative"], effects: [HIT_50] }], { castTime })]);
  assert.ok(area(1) < area(0.3) && area(0.3) < area(0), "every wind-up lowers the price strictly");
});

test("del.cone resolver: units inside range and angle are hit", () => {
  const s = duel(5);
  const b = operative(s, B);
  const inAngle = drone(s, 1, 39, 19);
  const outAngle = drone(s, 1, 37, 21);
  const far = drone(s, 1, 46, 17);
  equip(s, A, [active("fan", [{ block: "del.cone", range: 6, angle: 90, effects: [HIT_50] }])]);
  const log = cast(s, A, "fan", { x: 50, y: 17 }).log;
  // (3, 2) is 34 degrees off the axis: inside the 45 degree half-angle. (1, 4) is 76 degrees off.
  assert.deepEqual([b, inAngle, outAngle, far].map((u) => totalDamage(log, u)), [50, 50, 0, 0]);
});

test("del.cone price: a wider cone costs more where it can catch more: further Operatives in a team, more Drones without the wave rule", () => {
  const cone = (angle: number, o: { teamSize?: number; balance?: Record<string, unknown> } = {}): number =>
    total([active("s", [{ block: "del.cone", range: 6, angle, effects: [HIT_50] }], { castTime: 0.4 })], {}, o);
  assert.ok(cone(120, { teamSize: 4 }) > cone(30, { teamSize: 4 }), "a team of four");
  const rulesOff = { balance: { waveRules: { areaDroneHits: 0 } } };
  assert.ok(cone(120, rulesOff) > cone(30, rulesOff), "a duel with the wave rules off");
  // Even in a duel a wider cone is easier to land and strictly pricier, though far less steeply than in a team.
  assert.ok(cone(120) > cone(30));
  assert.ok(cone(120, { teamSize: 4 }) - cone(30, { teamSize: 4 }) > cone(120) - cone(30));
});

test("del.circle resolver: instant at the aim point within range; with a delay a telegraph lies there first", () => {
  const s = duel(8);
  const b = operative(s, B);
  const near = drone(s, 1, 45.5, 18);
  equip(s, A, [
    active("bomb", [{ block: "del.circle", range: 9, radius: 2, effects: [HIT_50] }]),
    active("late", [{ block: "del.circle", range: 9, radius: 2, delay: 1, effects: [HIT_50] }]),
  ]);
  const log = cast(s, A, "bomb", { x: 44, y: 17 }).log;
  assert.deepEqual([totalDamage(log, b), totalDamage(log, near)], [50, 50]);
  recharge(s, A);
  // An aim point beyond the range is pulled in: 9 m out, the target at 14 m is not reached.
  place(s, b, 50, 17);
  assert.equal(totalDamage(cast(s, A, "bomb", { x: 50, y: 17 }).log, b), 0);
  place(s, b, 44, 17);
  const c = cast(s, A, "late", { x: 44, y: 17 }, 20);
  assert.equal(totalDamage(c.log, b), 0, "not yet");
  assert.equal(s.world.entities.filter((e) => e.kind === "zone" && e.subtype === "telegraph").length, 1, "the telegraph is an entity");
  place(s, b, 48, 17);
  assert.equal(totalDamage(runLog(s, 15), b), 0, "the target walked out during the delay");
  assert.equal(s.world.entities.filter((e) => e.kind === "zone").length, 0);
});

test("del.circle price: the delay decides how much of it can be dodged", () => {
  const circle = (delay: number, radius = 2): number => total([active("s", [{ block: "del.circle", range: 9, radius, delay, affects: ["operative"], effects: [HIT_50] }])]);
  // Any delay gives counterplay (shields, stasis, blinks) and lowers price strictly; past escape time it drops steeply.
  assert.ok(circle(0.5) < circle(0));
  assert.ok(circle(1.5) < circle(0.5) * 0.7);
  assert.ok(circle(1.5, 4) > circle(1.5), "a larger circle is harder to leave");
});

test("del.nova resolver: around the owner at cast level, around the hit below another delivery", () => {
  const s = duel(8);
  const b = operative(s, B);
  const close = drone(s, 1, 38, 17);
  const byTarget = drone(s, 1, 45, 18);
  equip(s, A, [
    active("pulse", [{ block: "del.nova", radius: 3, effects: [HIT_50] }]),
    active("burst", [{ block: "del.target_enemy", range: 10, effects: [{ block: "del.nova", radius: 2, effects: [HIT_50] }] }]),
  ]);
  let log = cast(s, A, "pulse").log;
  assert.deepEqual([close, b, byTarget].map((u) => totalDamage(log, u)), [50, 0, 0]);
  log = cast(s, A, "burst", { target: b }).log;
  assert.deepEqual([close, b, byTarget].map((u) => totalDamage(log, u)), [0, 50, 50], "the blast is centred on the unit that was hit");
});

test("del.nova price: a larger area around the owner costs more", () => {
  const nova = (radius: number): number => total([active("s", [{ block: "del.nova", radius, effects: [HIT_50] }])]);
  assert.ok(nova(6) > nova(3));
});

test("del.attack resolver: the next basic attacks carry the effect, and nothing else does", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [active("charge", [{ block: "del.attack", count: 2, window: 5, onHit: [{ block: "dmg.direct", amount: 30, type: "override" }] }])]);
  assert.equal(cast(s, A, "charge").reason, null);
  orderAttack(s, A, b);
  const log = runLog(s, 100);
  // 4 attacks in 100 ticks at one per second; 50 Kinetic against 20 Plating is 41.67.
  const basics = log.filter((e) => e.type === "damage" && e.instance.sourceKind === "basicAttack").length;
  assert.ok(basics >= 3, `${basics} basic attacks`);
  const riders = log.filter((e) => e.type === "damage" && e.instance.programId === "charge");
  assert.equal(riders.length, 2, "exactly two attacks were empowered");
  assert.equal(a.statusCount, 0, "the empowerment is used up");
});

test("del.attack price: priced as a targeted delivery at attack range, per empowered attack, up to the attacks that land on Operatives", () => {
  const empower = (count: number): ReturnType<typeof price> => price([active("s", [{ block: "del.attack", count, onHit: [HIT_50] }])]);
  const one = empower(1);
  assert.ok(one.total < total([targeted("s", [HIT_50], 8)]), "attack range is shorter than 8 m");
  // Basic attacks land on Operatives at `attackOnOperatives` of the attacks possible; the uses that matter (g per
  // minute) cannot empower more attacks on Operatives than that. The value on Operatives grows with the count
  // until it reaches that number per minute.
  // Value on Operatives grows strictly with count while smoothly saturating toward landing / g.
  const g = one.programs[0].g;
  const landing = k("attackOnOperatives") * one.standing.fireRate * 60;
  const value = (b: ReturnType<typeof price>): number => termCredits(b, "value");
  let prev = value(one);
  for (const count of [2, 3, 5]) {
    const cur = value(empower(count));
    assert.ok(cur > prev && cur <= value(one) * (landing / g) + 1e-6, `count ${count}: ${cur} vs ${prev}`);
    prev = cur;
  }
});

test("del.delay resolver: children run after the delay, a fixed number of times; repeat 0 runs nothing", () => {
  const s = duel(5);
  const b = operative(s, B);
  const wave = (repeat: number): unknown =>
    active("wave" + repeat, [{ block: "del.delay", seconds: 1, repeat, interval: 0.5, then: [{ block: "del.nova", radius: 8, effects: [{ block: "dmg.direct", amount: 10, type: "override" }] }] }]);
  equip(s, A, [wave(3) as never, wave(0) as never]);
  const c = cast(s, A, "wave3", {}, 25);
  assert.equal(totalDamage(c.log, b), 0, "nothing in the first second");
  assert.equal(totalDamage(runLog(s, 12), b), 10, "the first run at 1.0 s");
  assert.equal(totalDamage(runLog(s, 45), b), 20, "two more at 1.5 s and 2.0 s, and then no more");
  assert.equal(totalDamage(cast(s, A, "wave0", {}, 90).log, b), 0);
});

test("del.delay price: repetitions multiply, and the delay is added to the warning", () => {
  const nova = { block: "del.nova", radius: 2, affects: ["operative"], effects: [HIT_50] };
  const now = total([active("s", [nova])]);
  const later = total([active("s", [{ block: "del.delay", seconds: 2, then: [nova] }])]);
  assert.ok(later < now, "everyone who saw the cast knows when it goes off");
  // Repetitions multiply the variable value above the per-Program base fee (25).
  const plainLater = withoutBurst([active("s", [{ block: "del.delay", seconds: 2, then: [nova] }])]) - 25;
  const plainThrice = withoutBurst([active("s", [{ block: "del.delay", seconds: 2, repeat: 3, then: [nova] }])]) - 25;
  assert.ok(Math.abs(plainThrice - 3 * plainLater) <= 1, `${plainThrice} against ${plainLater}`);
  assert.equal(price([active("s", [{ block: "del.delay", seconds: 2, repeat: 0, then: [nova] }])]).programs[0].credits, 25, "nothing but the floor");
});

test("del.global resolver: reaches every enemy Operative on the map, seen or not; with requiresVision only the seen", () => {
  const s = duel(8);
  const b = operative(s, B);
  const hidden = operative(s, 3);
  equip(s, A, [
    active("strike", [{ block: "del.global", effects: [HIT_50] }]),
    active("scan", [{ block: "del.global", requiresVision: true, effects: [HIT_50] }]),
  ]);
  let log = cast(s, A, "strike").log;
  assert.deepEqual([totalDamage(log, b), totalDamage(log, hidden), totalDamage(log, operative(s, 1))], [50, 50, 0]);
  log = cast(s, A, "scan").log;
  assert.deepEqual([totalDamage(log, b), totalDamage(log, hidden)], [50, 0]);
});

test("del.global price: map-wide reach is among the most expensive deliveries; it reaches as many Operatives as the mode has, up to globalTargets", () => {
  const globalDef = active("s", [{ block: "del.global", effects: [HIT_50] }]);
  const visionDef = active("s", [{ block: "del.global", requiresVision: true, effects: [HIT_50] }]);
  const four = { teamSize: 4 };
  const global = total([globalDef], {}, four);
  assert.ok(global > total([targeted("s", [HIT_50], 30)], {}, four) * 2, "in a team of four");
  assert.ok(total([visionDef], {}, four) < global);
  assert.ok(total([visionDef]) < total([globalDef]), "and in a duel");
  // The value on Operatives counts min(globalTargets, team size) Operatives: one in a duel.
  const value = (o: { teamSize?: number }): number => termCredits(price([globalDef], {}, o), "value");
  const targets = k("globalTargets");
  assert.ok(Math.abs(value(four) / value({}) - Math.min(targets, 4) / Math.min(targets, 1)) < 1e-9);
});
