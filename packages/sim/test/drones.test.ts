import assert from "node:assert/strict";
import { test } from "node:test";
import { createDrone, getEntity, siegeCount } from "../src/index.ts";
import type { Entity } from "../src/index.ts";
import { hit, operative, place, run, scene, structure } from "./helpers.ts";

function drones(s: ReturnType<typeof scene>, team?: number): Entity[] {
  return s.world.entities.filter((e) => e.kind === "drone" && (team === undefined || e.team === team));
}

test("drones: a wave per lane and team every 30 s, the first after firstWaveSeconds (30 s)", () => {
  const s = scene({ waves: true });
  run(s, s.ctx.rules.drones.firstWave);
  assert.equal(drones(s).length, 0, "no Drones before the first wave");
  run(s, 1);
  assert.equal(drones(s, 0).length, 6);
  assert.equal(drones(s, 1).length, 6);
  for (const team of [0, 1]) {
    assert.deepEqual(drones(s, team).map((d) => d.subtype).sort(), ["melee", "melee", "melee", "ranged", "ranged", "ranged"]);
  }
  assert.equal(s.world.lanes[0].wavesSpawned, 1);
  run(s, 899);
  assert.equal(s.world.lanes[0].wavesSpawned, 1);
  run(s, 1);
  assert.equal(s.world.lanes[0].wavesSpawned, 2);
});

test("drones: starting values of the three types", () => {
  const s = scene();
  const melee = createDrone(s.ctx, s.world, 0, 0, "melee", 20, 24);
  const ranged = createDrone(s.ctx, s.world, 0, 0, "ranged", 21, 24);
  const siege = createDrone(s.ctx, s.world, 0, 0, "siege", 22, 24);
  assert.deepEqual([melee.maxHp, melee.atkDamage, melee.atkRange, melee.reward], [300, 12, 1.5, 20]);
  assert.deepEqual([ranged.maxHp, ranged.atkDamage, ranged.atkRange, ranged.reward], [200, 20, 6, 16]);
  assert.deepEqual([siege.maxHp, siege.atkDamage, siege.atkRange, siege.reward], [700, 40, 9, 45]);
  assert.equal(melee.speed, 3.5 / 30);
  assert.equal(melee.projSpeed, 0);
  assert.ok(ranged.projSpeed > 0);
});

test("drones: a siege Drone every third wave, more while the enemy Gate is down", () => {
  const s = scene();
  assert.equal(siegeCount(s.ctx, s.world, 0, 0, 1), 0);
  assert.equal(siegeCount(s.ctx, s.world, 0, 0, 2), 0);
  assert.equal(siegeCount(s.ctx, s.world, 0, 0, 3), 1);
  assert.equal(siegeCount(s.ctx, s.world, 0, 0, 6), 1);
  structure(s, "B.mid.gate").alive = false;
  assert.equal(siegeCount(s.ctx, s.world, 0, 0, 1), 1, "team A's waves are reinforced while B's Gate is down");
  assert.equal(siegeCount(s.ctx, s.world, 0, 0, 3), 2);
  assert.equal(siegeCount(s.ctx, s.world, 1, 0, 1), 0, "team B's waves are not");
});

test("drones: the third wave really contains the siege Drone", () => {
  const s = scene({ waves: true });
  run(s, s.ctx.rules.drones.firstWave + 2 * 900 + 1);
  assert.equal(s.world.lanes[0].wavesSpawned, 3);
  const newest = drones(s).filter((d) => d.subtype === "siege");
  assert.equal(newest.length, 2, "one per team");
});

test("drones: the team that is created first alternates from wave to wave", () => {
  const s = scene({ waves: true });
  run(s, s.ctx.rules.drones.firstWave + 1);
  const firstOfWave1 = Math.min(...drones(s).map((d) => d.id));
  const team1 = (getEntity(s.world, firstOfWave1) as Entity).team;
  const seen = new Set(drones(s).map((d) => d.id));
  run(s, 900);
  const wave2 = drones(s).filter((d) => !seen.has(d.id));
  const team2 = (getEntity(s.world, Math.min(...wave2.map((d) => d.id))) as Entity).team;
  assert.notEqual(team1, team2);
});

test("drones: an unopposed Drone walks its lane and attacks the first vulnerable structure", () => {
  const s = scene();
  const d = createDrone(s.ctx, s.world, 0, 0, "melee", 14, 20);
  const outer = structure(s, "B.mid.outer");
  run(s, 20 * 30);
  assert.equal(d.targetId, outer.id);
  assert.ok(outer.hp < outer.maxHp, "the Node takes damage");
  const dist = Math.sqrt((d.x - outer.x) ** 2 + (d.y - outer.y) ** 2);
  assert.ok(dist <= 1.5 + outer.radius + 1e-9, `in melee range, ${dist}`);
});

test("drones: target order is Drones, then structures, then Operatives; siege Drones take structures first", () => {
  const s = scene();
  const enemyOp = operative(s, 2);
  place(s, enemyOp, 46, 22);
  const enemyDrone = createDrone(s.ctx, s.world, 1, 0, "melee", 47, 18);
  const melee = createDrone(s.ctx, s.world, 0, 0, "melee", 45, 20);
  const siege = createDrone(s.ctx, s.world, 0, 0, "siege", 44, 20);
  place(s, enemyDrone, 47, 18);
  // Hold the enemy Drone in place so that distances stay as staged.
  enemyDrone.speed = 0;
  run(s, 12);
  assert.equal(melee.targetId, enemyDrone.id, "an ordinary Drone picks the enemy Drone");
  assert.equal(siege.targetId, structure(s, "B.mid.outer").id, "a siege Drone picks the structure");
  hit(s, enemyDrone, 1000, melee);
  run(s, 12);
  assert.equal(melee.targetId, structure(s, "B.mid.outer").id, "with no Drone left, the structure comes before the Operative");
  structure(s, "B.mid.outer").alive = false;
  structure(s, "B.mid.gate").alive = false;
  run(s, 12);
  assert.equal(melee.targetId, enemyOp.id, "the Operative is last");
});

test("drones: they do not attack what their team cannot see", () => {
  const s = scene();
  const hidden = operative(s, 2);
  place(s, hidden, 40, 24);
  const d = createDrone(s.ctx, s.world, 0, 0, "ranged", 38, 20);
  place(s, d, 38, 20);
  run(s, 30);
  assert.notEqual(d.targetId, hidden.id, "an Operative in cover is no target from outside");
  assert.equal(hidden.hp, 600);
});

test("drones: optional growth scales Integrity and damage of new Drones with match time", () => {
  const s = scene({ balance: { drones: { growthPerMinute: 0.1 } } });
  s.world.tick = 10 * 60 * 30;
  const d = createDrone(s.ctx, s.world, 0, 0, "melee", 20, 24);
  assert.equal(d.maxHp, 600);
  assert.equal(d.atkDamage, 24);
});
