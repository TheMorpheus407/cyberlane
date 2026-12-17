import assert from "node:assert/strict";
import { test } from "node:test";
import { getEntity, hashWorld, isOpen } from "../src/index.ts";
import { loadMap, operative, place, run, scene, send } from "./helpers.ts";

test("world: entities are created in a fixed order and ids follow it", () => {
  const s = scene();
  const kinds = s.world.entities.map((e) => e.kind);
  assert.deepEqual(kinds.slice(0, 6), Array(6).fill("structure"));
  assert.deepEqual(kinds.slice(6, 10), Array(4).fill("operative"));
  assert.deepEqual(kinds.slice(10), ["neutral", "neutral"]);
  s.world.entities.forEach((e, i) => {
    assert.equal(e.id, i + 1);
    assert.equal(getEntity(s.world, e.id), e);
  });
});

test("world: seats, teams, spawn points and starting values", () => {
  const s = scene();
  assert.deepEqual(s.world.players.map((p) => p.team), [0, 0, 1, 1]);
  assert.deepEqual(s.world.players.map((p) => p.slot), [0, 1, 0, 1]);
  for (const p of s.world.players) {
    const e = operative(s, p.seat);
    const spawn = s.ctx.bases[p.team].spawns[p.slot];
    assert.deepEqual([e.x, e.y], [spawn.x, spawn.y]);
    assert.equal(p.credits, 1100);
    assert.equal(e.hp, 600);
    assert.equal(e.maxHp, 600);
    assert.equal(e.radius, 0.5);
    assert.equal(e.atkDamage, 50);
    assert.equal(e.atkRange, 6);
    assert.equal(e.vision, 14);
    assert.equal(e.plating, 20);
    assert.equal(e.firewall, 20);
    assert.equal(e.seat, p.seat);
    assert.equal(e.alive, true);
  }
});

test("world: what exists at the start is known to both teams under the same handles", () => {
  const s = scene();
  for (const e of s.world.entities) {
    assert.ok(e.alias[0] > 0);
    assert.equal(e.alias[0], e.alias[1]);
    assert.equal(s.world.teams[0].entityOfAlias.get(e.alias[0]), e.id);
    assert.equal(s.world.teams[1].entityOfAlias.get(e.alias[1]), e.id);
  }
});

test("world: District has two Gates per team, six camps per half and both objectives", () => {
  const s = scene({ map: loadMap("district"), teamSize: 4 });
  const gates = s.world.structures.filter((e) => e.subtype === "gate");
  assert.equal(gates.filter((e) => e.team === 0).length, 2);
  assert.equal(gates.filter((e) => e.team === 1).length, 2);
  assert.equal(s.world.camps.length, 12);
  const objectives = s.world.entities.filter((e) => e.kind === "neutral" && e.campId < 0).map((e) => e.subtype);
  assert.deepEqual(objectives.sort(), ["relay", "wrecker"]);
  assert.deepEqual([s.world.relay.entityId > 0, s.world.wrecker.entityId > 0], [true, true]);
  assert.equal(s.world.players.length, 8);
});

test("world: the hash changes with the state and only with the state", () => {
  const a = scene();
  const b = scene();
  assert.equal(hashWorld(a.world), hashWorld(b.world));
  run(a, 30);
  run(b, 30);
  assert.equal(hashWorld(a.world), hashWorld(b.world));
  operative(b, 0).hp -= 1e-9;
  assert.notEqual(hashWorld(a.world), hashWorld(b.world), "a difference in the last bits of one number shows");
});

test("movement: an Operative walks to its goal at its move speed", () => {
  const s = scene();
  const e = operative(s, 0);
  place(s, e, 20, 24);
  send(s, 0, { type: "move", x: 40, y: 24 });
  run(s, 3);
  assert.deepEqual([e.x, e.y], [20, 24], "nothing happens before the window boundary");
  run(s, 60);
  assert.ok(Math.abs(e.x - 30) < 0.5, `after two seconds about 10 m are covered, got ${e.x - 20}`);
  run(s, 90);
  assert.deepEqual([e.x, e.y], [40, 24]);
  assert.equal(e.order, 0, "the order ends on arrival");
});

test("movement: bodies never end up inside walls or structures", () => {
  const s = scene();
  const e = operative(s, 0);
  place(s, e, 36, 18);
  const goals = [
    [40, 39],
    [30, 20],
    [40, 0],
    [79, 20],
    [40, 11],
  ];
  for (const [x, y] of goals) {
    send(s, 0, { type: "move", x, y });
    for (let i = 0; i < 150; i++) {
      run(s, 1);
      assert.ok(isOpen(s.ctx.grid, e.x, e.y), `centre on ground at ${e.x},${e.y}`);
      for (const [ox, oy] of [[0.45, 0], [-0.45, 0], [0, 0.45], [0, -0.45]]) {
        const c = Math.floor((e.y + oy) / 0.5) * s.ctx.grid.cols + Math.floor((e.x + ox) / 0.5);
        assert.equal(s.ctx.grid.free[c], 1, `body clear of walls at ${e.x},${e.y}`);
      }
    }
  }
});

test("movement: a unit pushed into a wall is pushed back out", () => {
  const s = scene();
  const e = operative(s, 0);
  place(s, e, 40, 14.1);
  run(s, 1);
  assert.ok(e.y >= 14.49, `pushed out to ${e.y}`);
});

test("movement: units that overlap are separated", () => {
  const s = scene();
  const a = operative(s, 0);
  const b = operative(s, 2);
  place(s, a, 40, 20);
  place(s, b, 40, 20);
  run(s, 20);
  const d = Math.sqrt((a.x - b.x) ** 2 + (a.y - b.y) ** 2);
  assert.ok(d >= 0.95, `distance ${d} for two radii of 0.5`);
  assert.ok(a.x < b.x, "from the same spot the lower id goes left");
});

test("movement: allies arriving at the same point separate across their facing", () => {
  const s = scene();
  const a = operative(s, 0);
  const b = operative(s, 1);
  place(s, a, 40, 20);
  place(s, b, 40, 20);
  run(s, 1);
  assert.equal(a.x, b.x);
  assert.ok(b.y - a.y >= 0.75, "both allies get room on the first tick");
  run(s, 19);
  assert.ok(b.y - a.y >= 0.95, "the allies keep their separation at rest");
});

test("movement: a wave does not run into itself", () => {
  const s = scene({ waves: true });
  run(s, s.ctx.rules.drones.firstWave + 90);
  const drones = s.world.entities.filter((e) => e.kind === "drone" && e.team === 0);
  assert.equal(drones.length, 6);
  for (const a of drones) {
    for (const b of drones) {
      if (a.id >= b.id) continue;
      const d = Math.sqrt((a.x - b.x) ** 2 + (a.y - b.y) ** 2);
      assert.ok(d >= (a.radius + b.radius) * 0.6, `drones ${a.id} and ${b.id} are ${d} apart`);
    }
  }
});
