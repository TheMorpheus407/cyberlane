// Drones wait a bit before they spawn. The first wave leaves a few
// seconds after an Operative that walked from its spawn has reached the middle of its lane; later waves keep
// their rhythm.
import assert from "node:assert/strict";
import { test } from "node:test";
import { createContext, createPathScratch, createWorld, findPath, pathLength, step } from "../src/index.ts";
import { loadBalance, loadMap, loadModes } from "./helpers.ts";

/** The point halfway along a lane's waypoints. */
function middle(w: readonly { x: number; y: number }[]): { x: number; y: number } {
  let total = 0;
  for (let i = 1; i < w.length; i++) total += Math.hypot(w[i].x - w[i - 1].x, w[i].y - w[i - 1].y);
  let left = total / 2;
  for (let i = 1; i < w.length; i++) {
    const seg = Math.hypot(w[i].x - w[i - 1].x, w[i].y - w[i - 1].y);
    if (left <= seg) return { x: w[i - 1].x + ((w[i].x - w[i - 1].x) * left) / seg, y: w[i - 1].y + ((w[i].y - w[i - 1].y) * left) / seg };
    left -= seg;
  }
  return w[w.length - 1];
}

for (const mode of ["4v4", "2v2", "1v1"]) {
  test(`first wave (${mode}): every Operative reaches the middle of its lane a few seconds before the first Drones leave`, () => {
    const data = loadModes()[mode];
    const ctx = createContext(loadMap(data.maps[0]), loadBalance(), data);
    const hz = ctx.rules.tickRate;
    const first = ctx.rules.drones.firstWave;
    const scratch = createPathScratch(ctx.grid);
    let slowest = 0;
    for (const lane of ctx.map.lanes) {
      const mid = middle(lane.waypoints);
      for (const base of ctx.bases) {
        for (const spawn of base.spawns) {
          const path = findPath(ctx.grid, scratch, spawn.x, spawn.y, mid.x, mid.y, ctx.rules.operative.radius);
          assert.ok(path, "the lane's middle is reachable");
          slowest = Math.max(slowest, pathLength(spawn.x, spawn.y, path) / ctx.rules.operative.speed);
        }
      }
    }
    assert.ok(first >= slowest + 2 * hz && first <= slowest + 8 * hz, `first wave at ${first / hz} s, the slowest walk takes ${(slowest / hz).toFixed(1)} s`);
    assert.equal(ctx.rules.drones.waveInterval, 30 * hz, "later waves every 30 s");

    const world = createWorld(ctx, 1);
    const drones = (): number => world.entities.filter((e) => e.kind === "drone" && e.alive).length;
    while (world.tick < first) step(ctx, world);
    assert.equal(drones(), 0, "no Drone before the first wave");
    step(ctx, world);
    assert.ok(drones() > 0, "the first wave leaves on time");
  });
}
