// Rules that came out of play: an escape ends the attack order (nothing turns the figure
// round to its old target), and basic attacks are targeted (they follow their target until they hit and are no
// projectiles for barriers).
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Entity } from "../src/index.ts";
import { ORDER_ATTACK, ORDER_MOVE, ORDER_NONE } from "../src/index.ts";
import { operative, orderAttack, place, run, runUntilApplied, scene, send } from "./helpers.ts";
import type { Scene } from "./helpers.ts";
import { A, B, active, cast, equip } from "./programs.ts";

const DASH = active("dash", [{ block: "mob.dash", distance: 8, speed: 30, toward: "aim" }]);
const BLINK = active("blink", [{ block: "mob.blink", distance: 8 }]);
const LEAP = active("leap", [{ block: "mob.leap", distance: 8, speed: 25 }]);
const LUNGE = active("lunge", [{ block: "del.target_enemy", range: 12, effects: [{ block: "mob.dash", distance: 10, speed: 30, toward: "target" }] }]);

/** A attacks B from 5 m with the attack order in force and at least one shot fired. */
function fight(): { s: Scene; a: Entity; b: Entity } {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [DASH, BLINK, LEAP, LUNGE]);
  place(s, a, 40, 20);
  place(s, b, 45, 20);
  b.maxHp = 100000;
  b.hp = 100000;
  orderAttack(s, A, b);
  run(s, 6);
  assert.equal(a.order, ORDER_ATTACK);
  return { s, a, b };
}

/** Runs `ticks` and counts the basic attacks `e` released in that time (each one starts its attack timer anew). */
function shots(s: Scene, e: Entity, ticks: number): number {
  let n = 0;
  for (let i = 0; i < ticks; i++) {
    const ready = e.atkReadyTick;
    run(s, 1);
    if (e.atkReadyTick > ready) n++;
  }
  return n;
}

for (const escape of ["dash", "blink", "leap"]) {
  test(`escape: a ${escape} away ends the attack order; the Operative stays where it lands and does not attack again`, () => {
    const { s, a } = fight();
    assert.equal(cast(s, A, escape, { x: 20, y: 20 }).reason, null);
    assert.equal(a.order, ORDER_NONE, "the attack order ended with the escape");
    assert.equal(a.targetId, 0);
    assert.equal(shots(s, a, 60), 0, "no attack after the escape");
    assert.ok(a.x < 33, `the Operative got away (${a.x.toFixed(2)})`);
    const landed = a.x;
    assert.equal(shots(s, a, 60), 0);
    assert.equal(a.x, landed, "it does not walk back to the old target");
    assert.equal(a.order, ORDER_NONE);
  });
}

test("escape: a dash during an attack-move ends the attack-move; no new target is taken afterwards", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [DASH]);
  place(s, a, 40, 20);
  place(s, b, 45, 20);
  b.maxHp = 100000;
  b.hp = 100000;
  assert.ok(send(s, A, { type: "attackMove", x: 47, y: 20 }));
  runUntilApplied(s);
  run(s, 3);
  assert.equal(a.order, ORDER_ATTACK, "the attack-move took the enemy in range");
  assert.equal(cast(s, A, "dash", { x: 20, y: 20 }).reason, null);
  assert.equal(a.amActive, false);
  assert.equal(shots(s, a, 90), 0, "no attack after the escape");
  assert.equal(a.order, ORDER_NONE);
  assert.ok(a.x < 33);
});

// The fault seen in play: after a gap closer towards a wall, away from the enemy for example, the figure walked back.
for (const escape of ["dash", "blink", "leap"]) {
  for (const [where, aim] of [["towards a wall", { x: 40, y: 8 }], ["into open ground", { x: 24, y: 20 }]] as const) {
    test(`gap closer: after a ${escape} ${where} the Operative stands where it ended; the walk clicked before ends`, () => {
      const { s, a } = fight();
      assert.ok(send(s, A, { type: "move", x: 56, y: 21 }));
      runUntilApplied(s);
      assert.equal(a.order, ORDER_MOVE);
      assert.equal(cast(s, A, escape, aim).reason, null);
      assert.equal(a.order, ORDER_NONE, "the walk ended with the cast");
      run(s, 30);
      const landed = { x: a.x, y: a.y };
      assert.ok(a.x < 41, `it went away from the clicked point (${a.x.toFixed(2)}, ${a.y.toFixed(2)})`);
      run(s, 60);
      assert.deepEqual({ x: a.x, y: a.y }, landed, "and does not walk back");
    });
  }
}

test("gap closer: a walk clicked after the cast, in the same window or during the dash, is walked from where it landed", () => {
  for (const later of [0, 4]) {
    const { s, a } = fight();
    assert.ok(send(s, A, { type: "move", x: 56, y: 21 }));
    runUntilApplied(s);
    assert.ok(send(s, A, { type: "cast", program: "dash", x: 40, y: 8 }));
    if (later > 0) runUntilApplied(s);
    run(s, later);
    assert.ok(send(s, A, { type: "move", x: 30, y: 17 }));
    runUntilApplied(s);
    run(s, 30 * 4);
    assert.ok(Math.hypot(a.x - 30, a.y - 17) < 1, `it reached the point clicked after the cast (${a.x.toFixed(2)}, ${a.y.toFixed(2)})`);
  }
});

test("gap closer: a dash at the attacked unit keeps the attack order", () => {
  const { s, a, b } = fight();
  place(s, b, 51, 20);
  assert.equal(cast(s, A, "lunge", { target: b }).reason, null);
  assert.equal(a.order, ORDER_ATTACK, "closing in on the target is no escape");
  assert.equal(a.targetId, b.id);
});

test("escape: a move order ends the attack; the Operative fires no further shot at the old target", () => {
  const { s, a } = fight();
  assert.ok(send(s, A, { type: "move", x: 20, y: 20 }));
  runUntilApplied(s);
  assert.equal(a.targetId, 0);
  assert.equal(shots(s, a, 90), 0);
  assert.equal(a.order, ORDER_MOVE);
});

test("targeted basic attack: a released shot follows a target that blinks out of range and hits it", () => {
  const { s, a, b } = fight();
  a.atkReadyTick = s.world.tick;
  const before = b.hp;
  let shot: Entity | undefined;
  for (let i = 0; i < 40 && !shot; i++) {
    run(s, 1);
    shot = s.world.entities.find((e) => e.kind === "projectile" && e.subtype === "basic" && e.srcId === a.id && !e.removed);
  }
  assert.ok(shot, "a shot is in flight");
  const hp = b.hp;
  send(s, A, { type: "stop" });
  place(s, b, 56, 23);
  assert.ok(Math.hypot(b.x - a.x, b.y - a.y) > a.atkRange * 2, "the target is far out of attack range");
  run(s, 90);
  assert.ok(b.hp < hp, `the shot arrived (${before} -> ${b.hp})`);
});

test("targeted basic attack: an enemy projectile barrier does not stop it, a Program's shot is stopped", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const ward = active("ward", [{ block: "def.projectile_block", range: 4, radius: 2, seconds: 6, integrity: 0, follow: false }]);
  const bolt = active("bolt", [{ block: "del.line", range: 16, width: 0.6, speed: 20, onHit: [{ block: "dmg.direct", amount: 120, type: "override" }] }]);
  equip(s, A, [bolt]);
  equip(s, B, [ward]);
  place(s, a, 40, 20);
  place(s, b, 45.5, 20);
  cast(s, B, "ward", { x: 43, y: 20 });
  const hp0 = b.hp;
  cast(s, A, "bolt", { x: 45.5, y: 20 });
  run(s, 20);
  assert.equal(b.hp, hp0, "the Program's shot was destroyed by the barrier");
  orderAttack(s, A, b);
  run(s, 30);
  assert.ok(b.hp < hp0, "the basic attack passed the barrier and hit");
});

test("targeted basic attack: only the target ends it (death, stasis); the attacker's death does not", () => {
  const dead = fight();
  dead.a.atkReadyTick = dead.s.world.tick;
  const inFlight = (s: Scene, a: Entity): Entity | undefined => s.world.entities.find((e) => e.kind === "projectile" && e.subtype === "basic" && e.srcId === a.id && !e.removed);
  for (let i = 0; i < 40 && !inFlight(dead.s, dead.a); i++) run(dead.s, 1);
  assert.ok(inFlight(dead.s, dead.a));
  place(dead.s, dead.b, 56, 23);
  const hp = dead.b.hp;
  dead.a.hp = 0;
  dead.a.alive = false;
  run(dead.s, 90);
  assert.ok(dead.b.hp < hp, "the shot outlives its attacker");

  const frozen = fight();
  equip(frozen.s, B, [active("freeze", [{ block: "def.stasis", seconds: 2 }])]);
  frozen.a.atkReadyTick = frozen.s.world.tick;
  for (let i = 0; i < 40 && !inFlight(frozen.s, frozen.a); i++) run(frozen.s, 1);
  place(frozen.s, frozen.b, 56, 23);
  send(frozen.s, A, { type: "stop" });
  const held = frozen.b.hp;
  cast(frozen.s, B, "freeze", {}, 2);
  assert.equal(frozen.b.hp, held);
  assert.equal(inFlight(frozen.s, frozen.a), undefined, "stasis ends the shot in flight");
});
