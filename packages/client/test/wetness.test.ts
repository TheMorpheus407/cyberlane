import assert from "node:assert/strict";
import { test } from "node:test";
import type { Field } from "../src/game/world/fields.ts";
import { POOL_LEVEL, RUNOFF, WET_DEPTH, WET_STEP, dampness, groundLevel, poolLevel, runoff, wetnessMap } from "../src/game/world/wetness.ts";

/** A straight road of `width` metres running along x: the signed distance to its two curbs. */
function road(length: number, width: number, range = WET_DEPTH): Field {
  const cols = Math.round(length / WET_STEP);
  const rows = Math.round((width + 4) / WET_STEP);
  const d = new Float32Array(cols * rows);
  for (let j = 0; j < rows; j++) {
    const y = (j + 0.5) * WET_STEP - 2;
    const inside = Math.min(y, width - y);
    for (let i = 0; i < cols; i++) d[j * cols + i] = Math.max(-range, Math.min(range, -inside));
  }
  return { cols, rows, step: WET_STEP, range, d };
}

function share(depth: number): number {
  let wet = 0;
  let n = 0;
  for (let x = 0.5; x < 240; x += 0.5) {
    for (let y = 0.5; y < 60; y += 0.5) {
      n++;
      if (poolLevel(x, y, depth) > POOL_LEVEL) wet++;
    }
  }
  return wet / n;
}

test("water collects in the gutters and runs off the crown", () => {
  assert.ok(runoff(0.8) > 0, "the gutter lies lower");
  assert.ok(runoff(6) < 0, "the crown lies higher");
  assert.equal(runoff(0), 0);
  const gutter = share(0.8);
  const crown = share(6);
  assert.ok(gutter > crown * 2, `gutters hold more puddles than the crown (${gutter.toFixed(3)} against ${crown.toFixed(3)})`);
  assert.ok(crown > 0.005 && crown < 0.12, `the middle of the road keeps a few small puddles (${crown.toFixed(3)})`);
  assert.ok(gutter < 0.45, `a gutter is not a canal (${gutter.toFixed(3)})`);
});

test("the wetness map is fixed to the ground and repeats exactly", () => {
  assert.equal(groundLevel(31.25, 77.5), groundLevel(31.25, 77.5));
  const a = wetnessMap(road(40, 12));
  const b = wetnessMap(road(40, 12));
  assert.deepEqual(a.bytes, b.bytes);
  assert.equal(a.bytes.length, a.cols * a.rows * 4);
});

test("nothing is wet outside the walkable ground, and depth grows from the curb to the middle", () => {
  const field = road(40, 12);
  const map = wetnessMap(field);
  const at = (i: number, j: number, c: number): number => map.bytes[(j * map.cols + i) * 4 + c];
  const outside = 2;
  assert.equal(at(40, outside, 0), 0);
  assert.equal(at(40, outside, 1), 0);
  assert.equal(at(40, outside, 2), 0);
  const curb = Math.round(2.4 / WET_STEP);
  const middle = Math.round(8 / WET_STEP);
  assert.ok(at(40, middle, 2) > at(40, curb, 2), "blue is the depth into the road");
  assert.ok(at(40, middle, 2) <= 255);
});

test("the asphalt is damp everywhere on the road and soaked beside standing water", () => {
  let least = 1;
  for (let x = 0.5; x < 120; x += 1.3) {
    for (const depth of [0.3, 1, 3, 6]) least = Math.min(least, dampness(x, 20 + x * 0.37, depth));
  }
  assert.ok(least > 0.08, `dry patches still take a little sheen (${least.toFixed(3)})`);
  assert.equal(dampness(10, 10, 0), 0);
  assert.equal(RUNOFF.gutter.length, 4);
});
