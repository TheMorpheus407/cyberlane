import assert from "node:assert/strict";
import { test } from "node:test";
import { createDrone, mitigate } from "../src/index.ts";
import { hit, operative, orderAttack, place, privateEvents, run, scene, send, runUntilApplied, aliasFor } from "./helpers.ts";

/** Two enemy Operatives five metres apart in the middle of the lane. */
function duel() {
  const s = scene();
  const a = operative(s, 0);
  const b = operative(s, 2);
  place(s, a, 36, 20);
  place(s, b, 41, 20);
  return { s, a, b };
}

test("damage: mitigation by damage type", () => {
  assert.equal(mitigate(100, 50, "kinetic", 20, 0), (50 * 100) / 120);
  assert.equal(mitigate(100, 50, "tech", 20, 0), 50, "Tech damage meets Firewall, not Plating");
  assert.equal(mitigate(100, 50, "tech", 0, 100), 25);
  assert.equal(mitigate(100, 50, "override", 300, 300), 50, "Override ignores both");
  assert.equal(mitigate(100, 50, "kinetic", -40, 0), 50, "negative defence does not amplify");
});

test("combat: a basic attack is a projectile with flight time", () => {
  const { s, a, b } = duel();
  orderAttack(s, 0, b);
  const shot = s.world.entities.find((e) => e.kind === "projectile");
  assert.ok(shot, "the attack launched a projectile");
  assert.equal(shot.srcId, a.id);
  assert.equal(b.hp, 600, "nothing has hit yet");
  let ticks = 0;
  while (b.hp === 600 && ticks < 30) {
    run(s, 1);
    ticks++;
  }
  // 4.5 m to the target's edge at 25 m/s: five or six ticks.
  assert.ok(ticks >= 4 && ticks <= 7, `impact after ${ticks} ticks`);
  assert.ok(Math.abs(600 - b.hp - (50 * 100) / 120) < 0.1, "50 Kinetic against 20 Plating (regeneration aside)");
  assert.ok(!s.world.entities.some((e) => e.kind === "projectile"), "the projectile is gone after the hit");
});

test("combat: attack rate is one attack per second for the base Operative", () => {
  const { s, b } = duel();
  orderAttack(s, 0, b);
  run(s, 5 * 30);
  const hits = Math.round((600 - b.hp) / ((50 * 100) / 120));
  assert.ok(hits === 5 || hits === 6, `${hits} hits in five seconds`);
});

test("combat: an attacker out of range closes in first", () => {
  const { s, a, b } = duel();
  place(s, a, 22, 20);
  orderAttack(s, 0, b);
  run(s, 30);
  assert.equal(b.hp, 600);
  assert.ok(a.x > 23, "walking towards the target");
  run(s, 5 * 30);
  assert.ok(b.hp < 600, "attacking once in range");
  const d = Math.sqrt((a.x - b.x) ** 2 + (a.y - b.y) ** 2);
  assert.ok(d <= 6.5 + 1e-9 && d > 5, `stops at range, distance ${d}`);
});

test("combat: every damage instance carries its source and origin", () => {
  const { s, a, b } = duel();
  orderAttack(s, 0, b);
  let found;
  for (let i = 0; i < 30 && !found; i++) {
    run(s, 1);
    found = s.world.events.find((e) => e.type === "damage");
  }
  assert.ok(found && found.type === "damage");
  assert.equal(found.targetId, b.id);
  assert.equal(found.instance.attackerId, a.id);
  assert.equal(found.instance.attackerSeat, 0);
  assert.equal(found.instance.attackerTeam, 0);
  assert.equal(found.instance.sourceKind, "basicAttack");
  assert.equal(found.instance.type, "kinetic");
  assert.equal(found.instance.programId, null);
  assert.ok(Math.abs(found.amount - (50 * 100) / 120) < 1e-9, "the event reports the damage actually taken");
});

test("combat: source kinds distinguish Operatives, Drones, structures and neutrals", () => {
  const s = scene({ armedStructures: true });
  const b = operative(s, 2);
  place(s, b, 36, 20);
  const drone = createDrone(s.ctx, s.world, 0, 0, "melee", 35, 21);
  place(s, drone, 35, 21);
  run(s, 90);
  const kinds = new Set<string>();
  for (let i = 0; i < 90; i++) {
    run(s, 1);
    for (const e of s.world.events) if (e.type === "damage" && e.targetId === b.id) kinds.add(e.instance.sourceKind);
  }
  assert.ok(kinds.has("drone"), "hit by the Drone");
  assert.ok(kinds.has("structure"), "hit by the outer Node");
});

test("combat: a projectile is lost when its target dies, and outlives its attacker", () => {
  const first = duel();
  orderAttack(first.s, 0, first.b);
  first.b.alive = false;
  run(first.s, 10);
  assert.ok(!first.s.world.entities.some((e) => e.kind === "projectile"), "lost");
  assert.equal(first.b.hp, 600);

  const second = duel();
  orderAttack(second.s, 0, second.b);
  second.a.alive = false;
  run(second.s, 10);
  assert.ok(second.b.hp < 600, "the shot of a dead attacker still lands");
});

test("combat: two units can kill each other in the same tick", () => {
  const { s, a, b } = duel();
  a.hp = 10;
  b.hp = 10;
  send(s, 0, { type: "attack", target: aliasFor(s, 0, b) });
  send(s, 2, { type: "attack", target: aliasFor(s, 2, a) });
  runUntilApplied(s);
  run(s, 12);
  assert.equal(a.alive, false);
  assert.equal(b.alive, false);
  assert.equal(s.world.players[0].kills, 1);
  assert.equal(s.world.players[2].kills, 1);
  assert.equal(s.world.players[0].deaths, 1);
  assert.equal(s.world.players[2].deaths, 1);
});

test("combat: melee hits land in the tick of the attack", () => {
  const s = scene();
  const b = operative(s, 2);
  place(s, b, 40, 20);
  const drone = createDrone(s.ctx, s.world, 0, 0, "melee", 39, 20);
  place(s, drone, 39, 20);
  let fired = -1;
  for (let i = 0; i < 30 && fired < 0; i++) {
    const before = b.hp;
    run(s, 1);
    if (b.hp < before) fired = i;
  }
  assert.ok(fired >= 0, "the Drone attacks an Operative when nothing else is near");
  assert.ok(!s.world.entities.some((e) => e.kind === "projectile"), "no projectile for a melee attack");
  // 12 Kinetic at the wave rule's 85 % on Operatives, against 20 Plating (regeneration aside).
  const factor = s.ctx.rules.waves.droneOperativeDamageFactor ?? 1;
  assert.ok(Math.abs(600 - b.hp - (12 * factor * 100) / 120) < 0.1, `a melee Drone's hit on an Operative: ${600 - b.hp}`);
});

test("combat: no friendly fire; own Drones only with the explicit switch", () => {
  const s = scene();
  const a = operative(s, 0);
  const ally = operative(s, 1);
  place(s, a, 36, 20);
  place(s, ally, 38, 20);
  const own = createDrone(s.ctx, s.world, 0, 0, "melee", 37, 22);
  place(s, own, 37, 22);

  send(s, 0, { type: "attack", target: aliasFor(s, 0, ally) });
  runUntilApplied(s);
  assert.equal(privateEvents(s, 0, "rejected")[0].reason, "friendly");

  send(s, 0, { type: "attack", target: aliasFor(s, 0, own) });
  runUntilApplied(s);
  assert.equal(privateEvents(s, 0, "rejected")[0].reason, "ownDroneNeedsAllowOwn");
  run(s, 60);
  assert.equal(own.hp, 300);

  orderAttack(s, 0, own, true);
  run(s, 60);
  assert.ok(own.hp < 300, "with allowOwn the own Drone can be attacked");

  send(s, 0, { type: "attack", target: aliasFor(s, 0, a) });
  runUntilApplied(s);
  assert.equal(privateEvents(s, 0, "rejected")[0].reason, "self");
});

test("combat: damage to an invulnerable or placeholder target has no effect", () => {
  const s = scene();
  const a = operative(s, 0);
  const gate = s.world.structures[4];
  assert.equal(gate.subtype, "gate");
  hit(s, gate, 500, a);
  assert.equal(gate.hp, gate.maxHp, "the Gate is protected while the outer Node stands");
});
