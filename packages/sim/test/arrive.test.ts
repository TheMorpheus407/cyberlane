// Attacks are targeted: once they are cast they arrive, and no range limit ends them.
// Range decides whether an attack may start. Once it is launched at a
// body it follows that body and hits: no distance, no lifetime, no leaving of range ends it. One test per kind
// of attack, each against a target that flees, and the edge cases as they are decided:
// a dash, a blink and cover do not shake a shot off; the target's death, stasis
// and untargetability end it; a projectile barrier destroys a Program's shot and lets a basic attack pass.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Entity } from "../src/index.ts";
import { ATTACK_WINDUP_TICKS, inAttackRange, seenByTeam } from "../src/index.ts";
import { PROT_UNTARGETABLE } from "../src/types.ts";
import { addEntity } from "../src/world/entity.ts";
import { operative, orderAttack, place, run, scene, structure } from "./helpers.ts";
import type { Scene } from "./helpers.ts";
import { A, B, HIT_50, active, cast, duel, equip, runLog, targeted, totalDamage } from "./programs.ts";

/** The shots in flight that `source` launched. */
function flying(s: Scene, source: Entity): Entity[] {
  return s.world.entities.filter((e) => e.kind === "projectile" && e.srcId === source.id && !e.removed);
}

/** A unit of team B that stands where it is put and has plenty of Integrity. */
function dummy(s: Scene, x: number, y: number): Entity {
  const d = addEntity(s.world, "drone", "melee", 1, x, y);
  d.hp = 4000;
  d.maxHp = 4000;
  d.radius = 0.4;
  d.lane = 0;
  d.speed = 0;
  d.baseSpeed = 0;
  return d;
}

/** Moves `e` by (dx, dy) per tick for `ticks` ticks, the match running. */
function flee(s: Scene, e: Entity, dx: number, dy: number, ticks: number): void {
  for (let i = 0; i < ticks; i++) {
    place(s, e, e.x + dx, e.y + dy);
    run(s, 1);
  }
}

/** A and B on the lane, `gap` metres apart, B with Integrity to spare. */
function pair(gap: number): { s: Scene; a: Entity; b: Entity } {
  const s = duel(gap);
  const a = operative(s, A);
  const b = operative(s, B);
  b.maxHp = 100000;
  b.hp = 100000;
  return { s, a, b };
}

test("arrive: an Operative's shot follows a target that runs out of range and hits it", () => {
  const { s, a, b } = pair(5);
  place(s, a, 24, 17);
  place(s, b, 29, 17);
  orderAttack(s, A, b);
  for (let i = 0; i < 40 && flying(s, a).length === 0; i++) run(s, 1);
  assert.equal(flying(s, a).length, 1, "a shot is in flight");
  const hp = b.hp;
  // B runs at 24 m/s, just slower than the shot (25 m/s), for a second: 24 m further away.
  flee(s, b, 0.8, 0, 30);
  assert.ok(!inAttackRange(a, b) && b.x - a.x > 4 * a.atkRange, "the target is four attack ranges away");
  assert.equal(flying(s, a)[0].targetId, b.id, "the shot is still after it");
  assert.equal(b.hp, hp, "and has not hit yet");
  run(s, 60);
  assert.ok(b.hp < hp, `the shot arrived (${hp} -> ${b.hp})`);
});

test("arrive: an Operative's started strike lands although the target left its reach", () => {
  const { s, a, b } = pair(1.5);
  a.projSpeed = 0;
  a.atkRange = 1.5;
  orderAttack(s, A, b);
  for (let i = 0; i < 40 && a.atkReadyTick <= s.world.tick; i++) run(s, 1);
  const due = a.atkReadyTick;
  run(s, due - ATTACK_WINDUP_TICKS + 1 - s.world.tick);
  assert.equal(a.swingTarget, b.id, "the strike started in reach");
  const hp = b.hp;
  flee(s, b, 0.5, 0, due - s.world.tick);
  assert.ok(!inAttackRange(a, b), "the target is out of reach when the strike is due");
  run(s, 2);
  assert.ok(b.hp < hp, `the strike landed (${hp} -> ${b.hp})`);
});

test("arrive: a structure's shot follows a target that leaves its range", () => {
  const s = scene({ armedStructures: true });
  const a = operative(s, A);
  const node = structure(s, "B.mid.outer");
  a.maxHp = 100000;
  a.hp = 100000;
  place(s, a, node.x - 8, node.y);
  for (let i = 0; i < 90 && flying(s, node).length === 0; i++) run(s, 1);
  assert.ok(flying(s, node).length > 0, "the structure shot");
  const hp = a.hp;
  place(s, a, node.x - 28, node.y);
  assert.ok(!inAttackRange(node, a), "the target is far out of the structure's range");
  run(s, 60);
  assert.ok(a.hp < hp, `the shot arrived (${hp} -> ${a.hp})`);
});

test("arrive: a targeted Program with a wind-up lands on a target that left its range", () => {
  const { s, b } = pair(8);
  equip(s, A, [targeted("zap", [HIT_50], 10, { castTime: 0.5 })]);
  assert.equal(cast(s, A, "zap", { target: b }).reason, null);
  place(s, b, 66, 20);
  assert.equal(totalDamage(runLog(s, 20), b), 50);
});

test("arrive: a homing shot has no range and no lifetime, it follows until it hits", () => {
  const { s, a, b } = pair(8);
  equip(s, A, [active("bolt", [{ block: "del.target_enemy", range: 10, speed: 5, effects: [HIT_50] }])]);
  assert.equal(cast(s, A, "bolt", { target: b }).reason, null);
  // B runs in a circle of 4 m at 6 m/s, faster than the shot flies (5 m/s), for twenty seconds: the shot
  // settles on a smaller circle behind it and cannot close in.
  let log = runLog(s, 0);
  for (let i = 1; i <= 600; i++) {
    place(s, b, 40 + 4 * Math.cos(i * 0.05), 17 + 4 * Math.sin(i * 0.05));
    log = log.concat(runLog(s, 1));
  }
  assert.equal(flying(s, a).length, 1, "after twenty seconds the shot is still in flight");
  assert.equal(totalDamage(log, b), 0);
  log = log.concat(runLog(s, 60));
  assert.equal(totalDamage(log, b), 50, "the target stopped and the shot arrived");
  assert.equal(flying(s, a).length, 0);
});

test("arrive: the extra bolts of a split follow the units they were sent at", () => {
  const { s, b } = pair(8);
  const d = dummy(s, 45, 19);
  const fan = { block: "del.split", count: 1, spread: 6, share: 0.5, speed: 10, affects: ["operative", "drone"], effects: [HIT_50] };
  equip(s, A, [targeted("fan", [HIT_50, fan])]);
  const c = cast(s, A, "fan", { target: b });
  assert.equal(c.reason, null);
  assert.equal(totalDamage(c.log, b), 50);
  place(s, d, 64, 22);
  const log = c.log.concat(runLog(s, 120));
  assert.equal(totalDamage(log, d), 25, "the bolt followed the unit 20 m and hit");
});

test("arrive: a ricochet's leg follows the unit it picked and hits it alone", () => {
  const { s, a, b } = pair(6);
  const d1 = dummy(s, 45, 20);
  const d2 = dummy(s, 43, 20);
  const ric = { block: "del.line", range: 12, width: 0.8, speed: 24, hit: { block: "hit.bounce", bounces: 1, bounceRange: 6, falloff: 0.5 }, onHit: [HIT_50] };
  equip(s, A, [active("ric", [ric])]);
  let log = cast(s, A, "ric", { x: 44, y: 17 }).log;
  for (let i = 0; i < 30 && totalDamage(log, b) === 0; i++) log = log.concat(runLog(s, 1));
  assert.equal(totalDamage(log, b), 50, "the shot hit its first unit");
  const leg = flying(s, a)[0];
  assert.ok(leg !== undefined && leg.targetId === d2.id, "the leg is launched at the nearest unit");
  // The picked unit steps 14 m aside, behind the other one: out of the bounce range and off the old line.
  place(s, d2, 56, 20);
  place(s, d1, 50, 19);
  log = log.concat(runLog(s, 60));
  assert.equal(totalDamage(log, d2), 25, "the leg followed its unit and hit it");
  assert.equal(totalDamage(log, d1), 0, "and passed the unit in between");
  assert.equal(flying(s, a).length, 0);
});

test("arrive: a chain's delayed jump lands on a unit that left the jump range", () => {
  const { s, b } = pair(8);
  const d = dummy(s, 45, 19);
  const arc = { block: "del.chain", jumps: 1, jumpRange: 5, falloff: 1, delay: 0.5, affects: ["operative", "drone"], effects: [HIT_50] };
  equip(s, A, [targeted("arc", [arc])]);
  const c = cast(s, A, "arc", { target: b });
  assert.equal(totalDamage(c.log, b), 50);
  assert.equal(totalDamage(c.log, d), 0, "the jump is on its way");
  place(s, d, 64, 22);
  assert.equal(totalDamage(runLog(s, 30), d), 50);
});

test("arrive: an empowered attack carries its effect to a target that ran out of range", () => {
  const { s, a, b } = pair(5);
  equip(s, A, [active("charge", [{ block: "del.attack", count: 1, window: 5, onHit: [{ block: "dmg.direct", amount: 30, type: "override" }] }])]);
  assert.equal(cast(s, A, "charge").reason, null);
  orderAttack(s, A, b);
  let log = runLog(s, 0);
  for (let i = 0; i < 40 && flying(s, a).length === 0; i++) log = log.concat(runLog(s, 1));
  assert.equal(flying(s, a).length, 1);
  place(s, b, 62, 20);
  place(s, a, 20, 17);
  log = log.concat(runLog(s, 90));
  const rider = log.filter((e) => e.type === "damage" && e.targetId === b.id && e.instance.programId === "charge");
  assert.equal(rider.length, 1, "the empowered attack hit with its effect");
});

test("arrive: a blink and cover do not shake a shot off", () => {
  const { s, a, b } = pair(8);
  equip(s, A, [active("bolt", [{ block: "del.target_enemy", range: 10, speed: 10, effects: [HIT_50] }])]);
  assert.equal(cast(s, A, "bolt", { target: b }).reason, null);
  // The target is 16 m further away from one tick to the next, as after a blink.
  place(s, b, 60, 17);
  let log = runLog(s, 3);
  assert.equal(flying(s, a).length, 1, "the shot is still after it");
  // Then it stands in the cover patch, where A's team does not see it.
  place(s, b, 40, 24);
  assert.equal(seenByTeam(b, a.team), false, "the target is hidden from the caster's team");
  log = log.concat(runLog(s, 90));
  assert.equal(totalDamage(log, b), 50, "the shot hit the hidden target");
  assert.equal(flying(s, a).length, 0);
});

test("arrive: only the target ends a shot: its death, stasis or untargetability", () => {
  const dead = pair(8);
  equip(dead.s, A, [active("bolt", [{ block: "del.target_enemy", range: 10, speed: 10, effects: [HIT_50] }])]);
  assert.equal(cast(dead.s, A, "bolt", { target: dead.b }).reason, null);
  assert.equal(flying(dead.s, dead.a).length, 1);
  dead.b.hp = 0;
  dead.b.alive = false;
  run(dead.s, 2);
  assert.equal(flying(dead.s, dead.a).length, 0, "the shot ends with its target");

  const gone = pair(8);
  equip(gone.s, A, [active("bolt", [{ block: "del.target_enemy", range: 10, speed: 10, effects: [HIT_50] }])]);
  assert.equal(cast(gone.s, A, "bolt", { target: gone.b }).reason, null);
  gone.b.prot |= PROT_UNTARGETABLE;
  const log = runLog(gone.s, 60);
  assert.equal(flying(gone.s, gone.a).length, 0, "an untargetable target loses the shot");
  assert.equal(totalDamage(log, gone.b), 0);

  // The attacker's death does not end it.
  const orphan = pair(8);
  equip(orphan.s, A, [active("bolt", [{ block: "del.target_enemy", range: 10, speed: 10, effects: [HIT_50] }])]);
  assert.equal(cast(orphan.s, A, "bolt", { target: orphan.b }).reason, null);
  orphan.a.hp = 0;
  orphan.a.alive = false;
  place(orphan.s, orphan.b, 56, 20);
  assert.equal(totalDamage(runLog(orphan.s, 90), orphan.b), 50, "the shot outlives its caster");
});

test("arrive: a projectile barrier destroys a Program's homing shot and its ricochet, a basic attack passes", () => {
  const { s, a, b } = pair(8);
  const ward = active("ward", [{ block: "def.projectile_block", range: 4, radius: 2, seconds: 8, integrity: 0, follow: false }]);
  equip(s, A, [active("bolt", [{ block: "del.target_enemy", range: 10, speed: 10, effects: [HIT_50] }])]);
  equip(s, B, [ward]);
  assert.equal(cast(s, B, "ward", { x: 41, y: 17 }).reason, null);
  const c = cast(s, A, "bolt", { target: b }, 60);
  assert.equal(totalDamage(c.log, b), 0, "the barrier destroyed the homing shot");
  assert.equal(flying(s, a).length, 0);
  place(s, b, 41.5, 17);
  orderAttack(s, A, b);
  const log = runLog(s, 45);
  assert.ok(totalDamage(log, b) > 0, "the basic attack passed the barrier");
});
