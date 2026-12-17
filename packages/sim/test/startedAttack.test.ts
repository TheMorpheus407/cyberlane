// The rule: a started attack goes through. Range decides whether a basic attack
// starts; a started attack is released on time and hits although the target walks out of range during the
// wind-up, and the Operative's own following neither ends nor restarts it.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Entity } from "../src/index.ts";
import { ATTACK_WINDUP_TICKS, inAttackRange } from "../src/index.ts";
import { PROT_UNTARGETABLE } from "../src/types.ts";
import { operative, orderAttack, place, run, runUntilApplied, scene, send } from "./helpers.ts";
import type { Scene } from "./helpers.ts";
import { A, B } from "./programs.ts";

/** A attacks B, who stands `gap` metres away, and has just released its first attack. */
function duel(gap: number): { s: Scene; a: Entity; b: Entity } {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 40, 20);
  place(s, b, 40 + gap, 20);
  b.maxHp = 100000;
  b.hp = 100000;
  orderAttack(s, A, b);
  for (let i = 0; i < 30 && a.atkReadyTick <= s.world.tick; i++) run(s, 1);
  assert.ok(a.atkReadyTick > s.world.tick, "the first attack was released");
  return { s, a, b };
}

function runTo(s: Scene, tick: number): void {
  run(s, tick - s.world.tick);
}

test("started attack: a target that walks out of range during the wind-up is still hit, and the Operative stands until the release", () => {
  const { s, a, b } = duel(6);
  const due = a.atkReadyTick;
  runTo(s, due - ATTACK_WINDUP_TICKS + 1);
  assert.equal(a.swingTarget, b.id, "the attack started with the target in range");
  // The first attack has landed by now.
  const before = b.hp;
  const standX = a.x;
  // B walks away at 6 m/s and is out of range three ticks later.
  while (s.world.tick < due) {
    place(s, b, b.x + 0.2, 20);
    run(s, 1);
  }
  assert.ok(!inAttackRange(a, b), "the target is out of range when the attack is due");
  assert.equal(a.x, standX, "the Operative stood for its attack instead of following");
  run(s, 1);
  assert.ok(a.atkReadyTick > due, "the attack was released on time");
  run(s, 20);
  assert.ok(b.hp < before, `the attack hit (${before} -> ${b.hp})`);
  assert.ok(a.x > standX && inAttackRange(a, b), "after the release the Operative follows into range");
});

test("started attack: a target that leaves range before the wind-up begins is followed, not attacked", () => {
  const { s, a, b } = duel(6);
  const ready = a.atkReadyTick;
  runTo(s, ready - ATTACK_WINDUP_TICKS - 2);
  place(s, b, 50, 20);
  runTo(s, ready + 1);
  assert.equal(a.atkReadyTick, ready, "no attack started out of range");
  assert.ok(a.x > 40.5, "the Operative follows its target");
  run(s, 40);
  assert.ok(a.atkReadyTick > ready, "and attacks once it is in range again");
});

test("started attack: the player's own move order ends it unreleased, and a lost target ends it", () => {
  const moved = duel(6);
  const ready = moved.a.atkReadyTick;
  runTo(moved.s, ready - ATTACK_WINDUP_TICKS + 1);
  assert.ok(send(moved.s, A, { type: "move", x: 30, y: 20 }));
  runUntilApplied(moved.s);
  runTo(moved.s, ready + 10);
  assert.equal(moved.a.atkReadyTick, ready, "no attack after the move order");
  assert.equal(moved.a.swingTarget, 0);

  const { s, a, b } = duel(6);
  const due = a.atkReadyTick;
  runTo(s, due - ATTACK_WINDUP_TICKS + 1);
  b.prot |= PROT_UNTARGETABLE;
  runTo(s, due + 5);
  assert.equal(a.atkReadyTick, due, "an untargetable target ends the started attack");
});

test("started attack: the cadence against a target in range stays one attack per cooldown", () => {
  const { s, a } = duel(5);
  const released: number[] = [];
  for (let i = 0; i < 200; i++) {
    const ready = a.atkReadyTick;
    run(s, 1);
    if (a.atkReadyTick > ready) released.push(s.world.tick - 1);
  }
  assert.ok(released.length >= 6);
  for (let i = 1; i < released.length; i++) assert.equal(released[i] - released[i - 1], a.atkCooldown);
});
