import assert from "node:assert/strict";
import { test } from "node:test";
import { buildGrid, createPathScratch, findPath, lineClear, pathLength } from "../src/index.ts";
import type { Grid } from "../src/index.ts";
import { loadBalance, loadMap, tinyMap } from "./helpers.ts";

function tiny(): Grid {
  return buildGrid(tinyMap(), [{ x: 30, y: 20, r: 1.5 }]);
}

/** Every leg of the path must be a straight line over routable cells. */
function assertWalkable(g: Grid, sx: number, sy: number, path: number[]): void {
  let px = sx;
  let py = sy;
  for (let i = 0; i < path.length; i += 2) {
    assert.ok(lineClear(g, g.nav, px, py, path[i], path[i + 1]), `leg ${i / 2} from ${px},${py} to ${path[i]},${path[i + 1]}`);
    px = path[i];
    py = path[i + 1];
  }
}

test("pathfind: a clear line needs no search and ends exactly at the goal", () => {
  const g = tiny();
  const path = findPath(g, createPathScratch(g), 36, 18, 44, 22);
  assert.deepEqual(path, [44, 22]);
});

test("pathfind: routes around a wall and is smoothed to a few corners", () => {
  const g = tiny();
  const path = findPath(g, createPathScratch(g), 40, 6, 40, 20) as number[];
  assert.ok(path, "the alley is connected to the lane");
  assertWalkable(g, 40, 6, path);
  assert.deepEqual(path.slice(-2), [40, 20]);
  assert.ok(path.length / 2 <= 6, `expected a handful of corners, got ${path.length / 2}`);
  const length = pathLength(40, 6, path);
  assert.ok(length > 14 && length < 30, `detour length ${length}`);
});

test("pathfind: passes a structure on the lane instead of walking through it", () => {
  const g = tiny();
  const path = findPath(g, createPathScratch(g), 24, 20, 36, 20) as number[];
  assert.ok(path.length >= 4, "needs at least one corner");
  assertWalkable(g, 24, 20, path);
});

test("pathfind: a goal inside a structure or wall is snapped to the near side", () => {
  const g = tiny();
  const fromLeft = findPath(g, createPathScratch(g), 22, 20, 30, 20) as number[];
  const fromRight = findPath(g, createPathScratch(g), 38, 20, 30, 20) as number[];
  assert.ok(fromLeft[fromLeft.length - 2] < 30);
  assert.ok(fromRight[fromRight.length - 2] > 30);
  const intoWall = findPath(g, createPathScratch(g), 40, 20, 40, 28) as number[];
  assert.ok(intoWall[intoWall.length - 1] < 26, "ends on the lane, not in the wall");
});

test("pathfind: no route to a point far from any ground", () => {
  const g = tiny();
  assert.equal(findPath(g, createPathScratch(g), 40, 20, 5, 38), null);
});

test("pathfind: the same query gives the same path, whatever was searched before", () => {
  const g = tiny();
  const fresh = findPath(g, createPathScratch(g), 40, 6, 62, 22);
  const used = createPathScratch(g);
  findPath(g, used, 12, 20, 68, 20);
  findPath(g, used, 46, 6, 16, 22);
  assert.deepEqual(findPath(g, used, 40, 6, 62, 22), fresh);
});

test("pathfind: long routes across District are walkable", () => {
  const map = loadMap("district");
  const rules = loadBalance().structures;
  const g = buildGrid(map, map.structures.map((s) => ({ x: s.x, y: s.y, r: rules[s.kind].radius })));
  const scratch = createPathScratch(g);
  const a = map.bases[0].spawns[0];
  for (const target of [map.bases[1].spawns[0], map.camps[3], map.objectives[0], map.lanes[1].waypoints[3]]) {
    const path = findPath(g, scratch, a.x, a.y, target.x, target.y) as number[];
    assert.ok(path, `route to ${target.x},${target.y}`);
    assertWalkable(g, a.x, a.y, path);
  }
});
