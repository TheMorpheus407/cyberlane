import assert from "node:assert/strict";
import { test } from "node:test";
import { buildGrid, cellAt, coverAt, isNav, isOpen, lineClear, nearestNavCell } from "../src/index.ts";
import { loadBalance, loadMap, scene, tinyMap } from "./helpers.ts";

test("grid: 0.5 m cells from the map's walkable shapes", () => {
  const g = buildGrid(tinyMap(), []);
  assert.equal(g.cell, 0.5);
  assert.equal(g.cols, 160);
  assert.equal(g.rows, 80);
  assert.ok(isOpen(g, 40, 20), "lane centre is ground");
  assert.ok(isOpen(g, 40, 6), "alley is ground");
  assert.ok(!isOpen(g, 40, 11), "between alley and lane is wall");
  assert.ok(!isOpen(g, 40, 38), "outside the lane is wall");
  assert.ok(!isOpen(g, -1, 20) && cellAt(g, 200, 20) === -1, "outside the map");
});

test("grid: structures block bodies but not line of sight; routing keeps one cell of clearance", () => {
  const g = buildGrid(tinyMap(), [{ x: 30, y: 20, r: 1.5 }]);
  const c = cellAt(g, 30.2, 20.2);
  assert.equal(g.open[c], 1, "sight passes over a structure");
  assert.equal(g.free[c], 0, "bodies do not");
  assert.ok(!isNav(g, 31.8, 20.2), "the cell next to a structure is not routable");
  assert.ok(isNav(g, 33, 20.2));
  assert.ok(!isNav(g, 40, 14.2), "the cell next to a wall is not routable");
  assert.ok(isNav(g, 40, 15.2));
});

test("grid: cover patches are marked on the cells they contain", () => {
  const g = buildGrid(tinyMap(), []);
  assert.equal(coverAt(g, 40, 24), 0);
  assert.equal(coverAt(g, 37.2, 22.7), 0);
  assert.equal(coverAt(g, 40, 21), -1);
  assert.equal(coverAt(g, 44, 24), -1);
});

test("grid: lineClear follows the cells of a segment", () => {
  const g = buildGrid(tinyMap(), []);
  assert.ok(lineClear(g, g.open, 20, 20, 60, 20), "along the lane");
  assert.ok(!lineClear(g, g.open, 40, 6, 40, 20), "through the wall between alley and lane");
  assert.ok(lineClear(g, g.open, 34, 6, 34, 20), "down the connector");
  assert.ok(lineClear(g, g.open, 40, 20, 40, 20), "a point");
  assert.ok(!lineClear(g, g.open, 40, 20, 40, 39), "into the wall");
  assert.equal(lineClear(g, g.open, 20, 18, 60, 22), lineClear(g, g.open, 60, 22, 20, 18), "symmetric here");
});

test("grid: nearestNavCell snaps towards the reference point", () => {
  const g = buildGrid(tinyMap(), [{ x: 30, y: 20, r: 1.5 }]);
  const left = nearestNavCell(g, 30, 20, 10, 20, 16);
  const right = nearestNavCell(g, 30, 20, 60, 20, 16);
  assert.ok(left >= 0 && right >= 0);
  assert.ok((left % g.cols) * g.cell < 30, "approached from the left, the cell lies left of the structure");
  assert.ok((right % g.cols) * g.cell > 30, "approached from the right, right of it");
  assert.equal(nearestNavCell(g, 40, 39, 40, 20, 2), -1, "nothing within two cells of a point deep in the wall");
});

test("grid: both shipped maps are one connected region and contain every key point", () => {
  for (const id of ["district", "backstreet"]) {
    const map = loadMap(id);
    const rules = loadBalance().structures;
    const g = buildGrid(map, map.structures.map((s) => ({ x: s.x, y: s.y, r: rules[s.kind].radius })));
    assert.equal(g.regionCount, 1, `${id}: all routable ground is connected`);
    for (const b of map.bases) for (const p of b.spawns) assert.ok(isNav(g, p.x, p.y), `${id}: spawn ${p.x},${p.y}`);
    for (const c of map.camps) assert.ok(isNav(g, c.x, c.y), `${id}: camp ${c.id}`);
    for (const o of map.objectives) assert.ok(isOpen(g, o.x, o.y), `${id}: objective ${o.id}`);
    for (const l of map.lanes) for (const p of l.waypoints) assert.ok(isOpen(g, p.x, p.y), `${id}: lane ${l.id}`);
    for (const s of map.structures) assert.ok(isOpen(g, s.x, s.y), `${id}: structure ${s.id}`);
    for (const c of map.cover) assert.ok(coverAt(g, c.x, c.y) === c.id || !isOpen(g, c.x, c.y), `${id}: cover ${c.id}`);
  }
});

test("grid: District measures 240 m by 150 m and is mirrored left to right", () => {
  const map = loadMap("district");
  assert.equal(map.width, 240);
  assert.equal(map.height, 150);
  const g = buildGrid(map, []);
  let mismatches = 0;
  for (let cy = 0; cy < g.rows; cy++) {
    for (let cx = 0; cx < g.cols / 2; cx++) {
      if (g.open[cy * g.cols + cx] !== g.open[cy * g.cols + (g.cols - 1 - cx)]) mismatches++;
    }
  }
  assert.ok(mismatches <= 20, `at most a few boundary cells differ between the halves, got ${mismatches}`);
});

test("context: Drone routes of both teams are mirror images", () => {
  const s = scene({ map: loadMap("district"), teamSize: 4 });
  for (let lane = 0; lane < s.ctx.laneIds.length; lane++) {
    const a = s.ctx.routes[0][lane];
    const b = s.ctx.routes[1][lane];
    assert.equal(a.length, b.length);
    for (let i = 0; i < a.length; i += 2) {
      assert.equal(b[i], s.ctx.map.width - a[i]);
      assert.equal(b[i + 1], a[i + 1]);
    }
  }
});
