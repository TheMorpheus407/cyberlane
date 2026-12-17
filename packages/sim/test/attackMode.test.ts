// Whoever was in attack mode, from clicking an enemy for example, and then simply does nothing, keeps
// attacking. After an attack order the Operative stays in attack mode until the
// player orders something else: when its target is gone it takes the next enemy in range by the attack-move rule.
// The client's click sends the attack with `keep`; a script's plain attack still ends with its target.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Entity } from "../src/index.ts";
import { createDrone, ORDER_ATTACK, ORDER_MOVE, ORDER_NONE } from "../src/index.ts";
import { aliasFor, operative, orderAttack, place, run, runUntilApplied, scene, send, structure } from "./helpers.ts";
import type { Scene } from "./helpers.ts";
import { A } from "./programs.ts";

function drone(s: Scene, x: number, y: number, hp: number): Entity {
  const d = createDrone(s.ctx, s.world, 1, 0, "melee", x, y);
  d.speed = 0;
  d.hp = hp;
  return d;
}

/** The click on an enemy: an attack order that keeps attacking. */
function keepAttack(s: Scene, target: Entity): void {
  assert.ok(send(s, A, { type: "attack", target: aliasFor(s, A, target), keep: true }));
  runUntilApplied(s);
}

/** Runs until `e` is dead (at most three seconds). */
function untilDead(s: Scene, e: Entity): void {
  for (let i = 0; i < 90 && e.alive; i++) run(s, 1);
  assert.equal(e.alive, false);
  run(s, 1);
}

test("attack mode: when the clicked target dies the Operative takes the nearest enemy in range, units before structures", () => {
  const s = scene();
  const me = operative(s, A);
  place(s, me, 45, 20);
  const first = drone(s, 48, 20, 1);
  const near = drone(s, 43.5, 21, 1);
  const far = drone(s, 40.5, 20, 1);
  const node = structure(s, "B.mid.outer");
  run(s, 1);
  keepAttack(s, first);
  untilDead(s, first);
  assert.equal(me.order, ORDER_ATTACK);
  assert.equal(me.targetId, near.id, "the nearest enemy in range comes next");
  untilDead(s, near);
  assert.equal(me.targetId, far.id, "then the next unit, before the Node in range");
  untilDead(s, far);
  assert.equal(me.targetId, node.id, "the Node once no unit is left");
});

test("attack mode: with nothing in range it stands and takes the next enemy that comes into range; move and stop end it", () => {
  const s = scene();
  const me = operative(s, A);
  place(s, me, 36, 20);
  const only = drone(s, 39, 20, 1);
  run(s, 1);
  keepAttack(s, only);
  untilDead(s, only);
  assert.equal(me.order, ORDER_NONE);
  assert.equal(me.amActive, true, "still in attack mode");
  run(s, 60);
  assert.ok(Math.hypot(me.x - 36, me.y - 20) < 0.01, "standing where it was");
  const next = drone(s, 33, 20, 1000);
  run(s, 10);
  assert.equal(me.order, ORDER_ATTACK);
  assert.equal(me.targetId, next.id, "the enemy that came into range is attacked");

  assert.ok(send(s, A, { type: "move", x: 30, y: 21 }));
  runUntilApplied(s);
  assert.equal(me.order, ORDER_MOVE);
  assert.equal(me.amActive, false, "a move ends attack mode");
  keepAttack(s, next);
  assert.ok(send(s, A, { type: "stop" }));
  runUntilApplied(s);
  assert.equal(me.order, ORDER_NONE);
  assert.equal(me.amActive, false, "so does stop");
  run(s, 30);
  assert.equal(me.targetId, 0, "and nothing is taken up again");
});

test("attack mode: an attack without keep (a script's) ends with its target", () => {
  const s = scene();
  const me = operative(s, A);
  place(s, me, 45, 20);
  const first = drone(s, 48, 20, 1);
  drone(s, 43.5, 21, 1000);
  run(s, 1);
  orderAttack(s, A, first);
  untilDead(s, first);
  assert.equal(me.order, ORDER_NONE);
  assert.equal(me.amActive, false);
  run(s, 30);
  assert.equal(me.targetId, 0, "the other Drone in range is left alone");
});
