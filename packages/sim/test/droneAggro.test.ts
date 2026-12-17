// When an enemy attacks an Operative, that Operative's Drones focus the attacker. An enemy Operative that damages
// an Operative draws the fire of that Operative's lane Drones within their acquisition range of it for 3 s, renewed
// by every hit, as long as it stays within their leash and a target they may fight; then they go back to their
// own choice, or march on (droneMarch.test.ts).
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Entity } from "../src/index.ts";
import { createContext, createDrone, createWorld, getEntity, refreshDerived } from "../src/index.ts";
import { DRONE_AGGRO_SECONDS } from "../src/systems/droneAggro.ts";
import { routeProgress } from "../src/systems/drones.ts";
import { PROT_UNTARGETABLE } from "../src/types.ts";
import { loadBalance, loadMap, loadModes, operative, orderAttack, place, run, runUntilApplied, scene, send } from "./helpers.ts";
import type { Scene } from "./helpers.ts";

function drone(s: Scene, team: 0 | 1, x: number, y: number): Entity {
  const d = createDrone(s.ctx, s.world, team, 0, "ranged", x, y);
  d.speed = 0;
  d.maxHp = d.hp = 100000;
  return d;
}

/** Runs until `pred` holds (at most `ticks`); returns whether it did. */
function until(s: Scene, pred: () => boolean, ticks: number): boolean {
  for (let i = 0; i < ticks && !pred(); i++) run(s, 1);
  return pred();
}

test("drone aggro: an enemy Operative that hits an Operative draws the fire of the Drones around it, for 3 s after its last hit", () => {
  const s = scene();
  const a = operative(s, 0);
  const b = operative(s, 2);
  a.maxHp = a.hp = b.maxHp = b.hp = 100000;
  place(s, a, 40, 20);
  place(s, b, 45, 20);
  const near = drone(s, 0, 41, 18);
  const behind = drone(s, 0, 38, 21);
  const far = drone(s, 0, 28.5, 20);
  const foeDrone = drone(s, 1, 36.5, 20);
  refreshDerived(s.ctx, s.world);
  run(s, 12);
  assert.equal(near.targetId, foeDrone.id, "the Drones fight the enemy Drone first");
  assert.equal(behind.targetId, foeDrone.id);

  orderAttack(s, 2, a);
  assert.ok(until(s, () => near.targetId === b.id, 30), "the Drone next to the attacked Operative takes the attacker");
  assert.equal(behind.targetId, b.id, "so does the one behind it");
  assert.notEqual(far.targetId, b.id, "a Drone further away than its acquisition range does not");
  const hp = b.hp;
  run(s, 45);
  assert.ok(b.hp < hp, "the attacker takes the Drones' fire");

  // The attacker stops: 3 s after its last hit the Drones go back to their own choice.
  assert.ok(send(s, 2, { type: "stop" }));
  runUntilApplied(s);
  const lastHit = s.world.tick;
  run(s, Math.round(DRONE_AGGRO_SECONDS * 30) - 40);
  assert.equal(near.targetId, b.id, "the call still holds shortly before it runs out");
  assert.ok(until(s, () => near.targetId === foeDrone.id, 60), "then the Drone fights the enemy Drone again");
  assert.ok(s.world.tick - lastHit <= Math.round(DRONE_AGGRO_SECONDS * 30) + 20);
});

test("drone aggro: the call ends when the attacker leaves the leash or becomes untargetable; hitting a Drone calls nobody", () => {
  const s = scene();
  const a = operative(s, 0);
  const b = operative(s, 2);
  a.maxHp = a.hp = b.maxHp = b.hp = 100000;
  place(s, a, 40, 20);
  place(s, b, 45, 20);
  const near = drone(s, 0, 41, 18);
  const foeDrone = drone(s, 1, 36.5, 20);
  refreshDerived(s.ctx, s.world);
  orderAttack(s, 2, a);
  assert.ok(until(s, () => near.targetId === b.id, 30));
  place(s, b, 60, 20);
  run(s, 12);
  assert.equal(near.aggroId, 0, "out of the leash (acquisition range plus 4 m), the call is over");
  assert.equal(near.targetId, foeDrone.id);

  place(s, b, 45, 20);
  orderAttack(s, 2, a);
  assert.ok(until(s, () => near.targetId === b.id, 30));
  b.prot |= PROT_UNTARGETABLE;
  run(s, 12);
  assert.notEqual(near.targetId, b.id, "an untargetable attacker is dropped");
  b.prot &= ~PROT_UNTARGETABLE;

  send(s, 2, { type: "stop" });
  runUntilApplied(s);
  run(s, 30 * 4);
  orderAttack(s, 2, near);
  run(s, 60);
  assert.notEqual(near.targetId, b.id, "an Operative that hits a Drone draws no Drone's fire");
});

test("drone aggro, a match on backstreet: an Operative that attacks its enemy at the enemy's wave is focused, and the wave marches on when it runs", () => {
  const ctx = createContext(loadMap("backstreet"), loadBalance(), loadModes()["1v1"]);
  const s: Scene = { ctx, world: createWorld(ctx, 1) };
  for (const st of s.world.structures) st.atkDamage = 0;
  const a = operative(s, 0);
  const b = operative(s, 1);
  a.maxHp = a.hp = b.maxHp = b.hp = 100000;
  run(s, ctx.rules.drones.firstWave + 60);
  const wave = s.world.entities.filter((e) => e.kind === "drone" && e.team === 0 && e.alive);
  assert.equal(wave.length, 6, "team A's first wave is out");
  const route = ctx.routes[0][0];
  const lead = wave.reduce((p, q) => (routeProgress(route, q.x, q.y) > routeProgress(route, p.x, p.y) ? q : p));
  // A stands at its wave; B comes up the lane in front of it and attacks A.
  place(s, a, lead.x, lead.y + 1.5);
  place(s, b, lead.x + 5, lead.y + 1.5);
  orderAttack(s, 1, a);
  assert.ok(until(s, () => wave.filter((d) => d.targetId === b.id).length >= 4, 45), "the wave turns on the attacker");
  const hp = b.hp;
  run(s, 60);
  assert.ok(b.hp < hp, `the attacker takes the wave's fire (${hp} -> ${b.hp})`);

  // B runs home: once it is out of the leash the wave marches on, and no Drone walks back along the lane.
  const home = getEntity(s.world, b.id) as Entity;
  assert.ok(send(s, 1, { type: "move", x: ctx.bases[1].spawns[0].x, y: ctx.bases[1].spawns[0].y }));
  runUntilApplied(s);
  const best = new Map(wave.map((d) => [d.id, -Infinity]));
  let backs = 0;
  for (let i = 0; i < 30 * 8; i++) {
    run(s, 1);
    for (const d of wave) {
      if (!d.alive) continue;
      const p = routeProgress(route, d.x, d.y);
      if (d.targetId !== 0) {
        best.set(d.id, -Infinity);
        continue;
      }
      const was = best.get(d.id) as number;
      if (was > -Infinity && p < was - 0.75) backs++;
      best.set(d.id, Math.max(was, p));
    }
  }
  assert.ok(Math.hypot(home.x - lead.x, home.y - lead.y) > 12, "the attacker got away");
  assert.ok(wave.every((d) => d.targetId !== b.id), "nobody chases it any more");
  assert.equal(backs, 0, "no Drone walked back along the lane");
});
