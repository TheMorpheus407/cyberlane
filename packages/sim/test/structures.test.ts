import assert from "node:assert/strict";
import { test } from "node:test";
import { createDrone } from "../src/index.ts";
import { aliasFor, hit, loadMap, operative, orderAttack, place, privateEvents, run, runUntilApplied, scene, send, structure } from "./helpers.ts";

test("structures: starting values", () => {
  const s = scene({ armedStructures: true });
  const outer = structure(s, "A.mid.outer");
  const gate = structure(s, "A.mid.gate");
  const core = structure(s, "A.core");
  assert.deepEqual([outer.maxHp, outer.atkDamage, outer.atkRange, outer.atkCooldown], [2500, 140, 9, 33]);
  assert.deepEqual([gate.maxHp, gate.atkDamage, gate.atkRange], [3500, 200, 9.5]);
  assert.deepEqual([core.maxHp, core.atkDamage, core.atkRange], [5000, 220, 10]);
});

test("structures: they become vulnerable in order: outer Node, Gate, Core", () => {
  const s = scene();
  const a = operative(s, 0);
  const outer = structure(s, "B.mid.outer");
  const gate = structure(s, "B.mid.gate");
  const core = structure(s, "B.core");
  assert.deepEqual([outer.vulnerable, gate.vulnerable, core.vulnerable], [true, false, false]);

  // Attacks on protected structures are refused and do nothing, whatever the damage type.
  place(s, a, 56, 24);
  send(s, 0, { type: "attack", target: aliasFor(s, 0, gate) });
  runUntilApplied(s);
  assert.equal(privateEvents(s, 0, "rejected")[0].reason, "invulnerable");
  hit(s, gate, 9999, a, "override");
  hit(s, core, 9999, a, "override");
  run(s, 1);
  assert.equal(gate.hp, gate.maxHp);
  assert.equal(core.hp, core.maxHp);

  hit(s, outer, 9999, a);
  run(s, 2);
  assert.deepEqual([outer.alive, gate.vulnerable, core.vulnerable], [false, true, false]);

  hit(s, gate, 9999, a);
  run(s, 2);
  assert.deepEqual([gate.alive, core.vulnerable], [false, true]);
});

test("structures: Backstreet has the middle Node between outer Node and Gate", () => {
  const s = scene({ map: loadMap("backstreet"), teamSize: 1, armedStructures: true });
  const a = operative(s, 0);
  const outer = structure(s, "B.mid.outer");
  const middle = structure(s, "B.mid.middle");
  const gate = structure(s, "B.mid.gate");
  assert.deepEqual([middle.maxHp, middle.atkDamage], [3000, 170]);
  assert.deepEqual([outer.vulnerable, middle.vulnerable, gate.vulnerable], [true, false, false]);
  hit(s, outer, 9999, a);
  run(s, 2);
  assert.deepEqual([middle.vulnerable, gate.vulnerable], [true, false]);
  hit(s, middle, 9999, a);
  run(s, 2);
  assert.equal(gate.vulnerable, true);
});

test("structures: a Gate goes down, reinforces the enemy's waves, and returns with half Integrity", () => {
  const s = scene();
  const a = operative(s, 0);
  const gate = structure(s, "B.mid.gate");
  const core = structure(s, "B.core");
  hit(s, structure(s, "B.mid.outer"), 9999, a);
  run(s, 2);
  hit(s, gate, 9999, a);
  run(s, 2);
  const downAt = s.world.tick - 2;
  assert.equal(gate.alive, false);
  assert.equal(gate.restoreTick, downAt + 240 * 30);
  assert.equal(core.vulnerable, true);
  run(s, 240 * 30 - 10);
  assert.equal(gate.alive, false, "still down just before the time is up");
  run(s, 12);
  assert.equal(gate.alive, true);
  assert.equal(gate.hp, 1750);
  assert.equal(gate.vulnerable, true, "it can be taken down again");
  assert.equal(core.vulnerable, false, "the Core is protected again once every Gate is back");
});

test("structures: District's Core is open while at least one Gate is down and fires slower with both down", () => {
  const s = scene({ map: loadMap("district"), teamSize: 4, armedStructures: true });
  const a = operative(s, 0);
  const core = structure(s, "B.core");
  const normal = core.atkCooldown;
  assert.equal(core.vulnerable, false);
  for (const lane of ["top", "bottom"]) {
    hit(s, structure(s, `B.${lane}.outer`), 9999, a);
    run(s, 2);
  }
  hit(s, structure(s, "B.top.gate"), 9999, a);
  run(s, 2);
  assert.equal(core.vulnerable, true);
  assert.equal(core.atkCooldown, normal, "one Gate down: normal rate");
  hit(s, structure(s, "B.bottom.gate"), 9999, a);
  run(s, 2);
  assert.equal(core.atkCooldown, normal * 2, "both Gates down: half the rate");
  run(s, 240 * 30);
  assert.equal(core.vulnerable, false);
  assert.equal(core.atkCooldown, normal);
});

test("structures: with a single Gate the Core keeps its rate (decision for Backstreet)", () => {
  const s = scene({ armedStructures: true });
  const a = operative(s, 0);
  const core = structure(s, "B.core");
  const normal = core.atkCooldown;
  hit(s, structure(s, "B.mid.outer"), 9999, a);
  run(s, 2);
  hit(s, structure(s, "B.mid.gate"), 9999, a);
  run(s, 2);
  assert.equal(core.vulnerable, true);
  assert.equal(core.atkCooldown, normal);
});

test("structures: towers prefer Drones to Operatives", () => {
  const s = scene({ armedStructures: true });
  const tower = structure(s, "A.mid.outer");
  const enemy = operative(s, 2);
  place(s, enemy, 34, 22);
  const drone = createDrone(s.ctx, s.world, 1, 0, "melee", 37, 18);
  drone.speed = 0;
  place(s, drone, 37, 18);
  run(s, 3);
  assert.equal(tower.targetId, drone.id, "the Drone is the target although the Operative is closer");
  hit(s, drone, 9999, tower);
  run(s, 3);
  assert.equal(tower.targetId, enemy.id, "without Drones the Operative is shot");
  run(s, 60);
  assert.ok(enemy.hp < 600);
});

test("structures: an Operative that damages an allied Operative in range draws the tower's fire", () => {
  const s = scene({ armedStructures: true });
  const tower = structure(s, "A.mid.outer");
  const defender = operative(s, 0);
  const attacker = operative(s, 2);
  place(s, defender, 31, 23);
  place(s, attacker, 35, 23);
  const drone = createDrone(s.ctx, s.world, 1, 0, "melee", 37, 18);
  drone.speed = 0;
  drone.atkDamage = 0;
  drone.maxHp = 1000000;
  drone.hp = 1000000;
  place(s, drone, 37, 18);
  run(s, 3);
  assert.equal(tower.targetId, drone.id);
  orderAttack(s, 2, defender);
  run(s, 15);
  assert.ok(defender.hp < 600, "the attack has landed");
  assert.equal(tower.targetId, attacker.id, "the tower switches to the aggressor");
  // The aggressor walks out of range: back to the Drone.
  send(s, 2, { type: "move", x: 44, y: 23 });
  run(s, 90);
  assert.equal(tower.targetId, drone.id);
});

test("structures: destroying one pays every member of the other team", () => {
  const s = scene();
  const a = operative(s, 0);
  const before = s.world.players.map((p) => p.credits);
  hit(s, structure(s, "B.mid.outer"), 9999, a);
  run(s, 2);
  hit(s, structure(s, "B.mid.gate"), 9999, a);
  run(s, 2);
  const gained = s.world.players.map((p, i) => p.credits - before[i]);
  assert.equal(gained[0], gained[1], "both members of team A");
  assert.ok(gained[0] >= 150 + 250 && gained[0] <= 150 + 250 + 1, "Node 150 and Gate 250, plus passive income");
  assert.ok(gained[2] <= 1 && gained[3] <= 1, "team B gets nothing for its own losses");
});

test("structures: a destroyed Core ends the match; both at once is a draw", () => {
  const s = scene();
  const a = operative(s, 0);
  for (const id of ["B.mid.outer", "B.mid.gate"]) {
    hit(s, structure(s, id), 9999, a);
    run(s, 2);
  }
  hit(s, structure(s, "B.core"), 9999, a);
  run(s, 1);
  assert.equal(s.world.winner, 0);
  const tick = s.world.tick;
  run(s, 30);
  assert.equal(s.world.tick, tick, "the world stands still after the end");
  assert.equal(send(s, 0, { type: "stop" }), false, "no commands are accepted any more");

  const d = scene();
  const b = operative(d, 2);
  for (const team of ["A", "B"]) {
    for (const id of [`${team}.mid.outer`, `${team}.mid.gate`]) {
      hit(d, structure(d, id), 9999, team === "A" ? b : operative(d, 0));
      run(d, 2);
    }
  }
  hit(d, structure(d, "A.core"), 9999, b);
  hit(d, structure(d, "B.core"), 9999, operative(d, 0));
  run(d, 1);
  assert.equal(d.world.winner, 2, "draw");
});
