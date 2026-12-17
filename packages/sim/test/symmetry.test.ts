// Neither team may gain from the order in which things are created or searched. The maps are mirror images left
// to right; these tests check that the rules treat mirrored situations as mirror images.
import assert from "node:assert/strict";
import { test } from "node:test";
import { createPrng, getEntity, isNav, setGoal } from "../src/index.ts";
import type { Entity } from "../src/index.ts";
import { loadMap, operative, run, scene } from "./helpers.ts";
import type { Scene } from "./helpers.ts";

function mirroredPositions(s: Scene, list: Entity[]): string[] {
  return list.map((e) => `${e.subtype}:${(s.ctx.map.width - e.x).toFixed(6)}:${e.y.toFixed(6)}`).sort();
}

function positions(list: Entity[]): string[] {
  return list.map((e) => `${e.subtype}:${e.x.toFixed(6)}:${e.y.toFixed(6)}`).sort();
}

test("symmetry: a route for team B is the exact mirror image of team A's route in the mirrored situation", () => {
  for (const [mapId, teamSize] of [["district", 4], ["backstreet", 1]] as [string, number][]) {
    const s = scene({ map: loadMap(mapId), teamSize });
    const a = operative(s, 0);
    const b = operative(s, teamSize);
    const prng = createPrng(11);
    const w = s.ctx.map.width;
    let compared = 0;
    for (let i = 0; i < 4000 && compared < 300; i++) {
      const sx = prng.next() * w;
      const sy = prng.next() * s.ctx.map.height;
      if (!isNav(s.ctx.grid, sx, sy)) continue;
      const gx = prng.next() * w;
      const gy = prng.next() * s.ctx.map.height;
      for (const [e, x] of [[a, sx], [b, w - sx]] as [Entity, number][]) {
        e.x = x;
        e.y = sy;
        e.path = [];
        e.pathIdx = 0;
      }
      const foundA = setGoal(s.ctx, s.world, a, gx, gy);
      const foundB = setGoal(s.ctx, s.world, b, w - gx, gy);
      assert.equal(foundA, foundB, `${mapId}: reachable for both or for neither`);
      if (!foundA) continue;
      compared++;
      assert.equal(a.path.length, b.path.length, `${mapId}: same number of corners`);
      for (let k = 0; k < a.path.length; k += 2) {
        assert.ok(Math.abs(w - a.path[k] - b.path[k]) < 1e-9 && a.path[k + 1] === b.path[k + 1], `${mapId}: corner ${k / 2}`);
      }
    }
    assert.ok(compared >= 100, `${mapId}: compared ${compared} routes`);
  }
});

test("symmetry: waves spawn and march as mirror images, slot by slot", () => {
  const s = scene({ map: loadMap("backstreet"), teamSize: 1, waves: true });
  run(s, 301);
  const drones = s.world.entities.filter((e) => e.kind === "drone");
  const a = drones.filter((e) => e.team === 0);
  const b = drones.filter((e) => e.team === 1);
  assert.deepEqual(positions(b), mirroredPositions(s, a), "at the spawn");
  // Slot by slot: the n-th Drone of one team mirrors the n-th Drone of the other.
  for (let i = 0; i < a.length; i++) {
    assert.ok(Math.abs(s.ctx.map.width - a[i].x - b[i].x) < 1e-9 && Math.abs(a[i].y - b[i].y) < 1e-9, `slot ${i}`);
  }
  run(s, 15 * 30);
  const a2 = s.world.entities.filter((e) => e.kind === "drone" && e.team === 0);
  const b2 = s.world.entities.filter((e) => e.kind === "drone" && e.team === 1);
  for (let i = 0; i < a2.length; i++) {
    assert.ok(Math.abs(s.ctx.map.width - a2[i].x - b2[i].x) < 1e-6 && Math.abs(a2[i].y - b2[i].y) < 1e-6, `after 15 s, slot ${i}`);
  }
});

test("symmetry: camps on both halves are mirror images, member by member", () => {
  const s = scene({ map: loadMap("district"), teamSize: 4 });
  const camps = s.ctx.map.camps;
  for (let i = 0; i < camps.length; i++) {
    if (camps[i].side !== "A") continue;
    const twin = camps.findIndex((c) => c.side === "B" && c.type === camps[i].type && c.y === camps[i].y && Math.abs(c.x - (240 - camps[i].x)) < 1e-9);
    assert.ok(twin >= 0, `${camps[i].id} has a mirror camp`);
    const mine = s.world.camps[i].members.map((id) => getEntity(s.world, id) as Entity);
    const theirs = s.world.camps[twin].members.map((id) => getEntity(s.world, id) as Entity);
    for (let m = 0; m < mine.length; m++) {
      assert.ok(Math.abs(240 - mine[m].x - theirs[m].x) < 1e-9 && mine[m].y === theirs[m].y, `${camps[i].id} member ${m}`);
    }
  }
});
