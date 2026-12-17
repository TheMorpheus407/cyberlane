import assert from "node:assert/strict";
import { test } from "node:test";
import { MAX_PRESENCE, selectPresence, type Presence } from "../src/game/render/presenceSelect.ts";

const body = (x: number, z: number, weight = 1): Presence => ({ x, z, radius: 0.5, weight, zone: false });

test("everything gets a slot while there are enough", () => {
  const all = [body(0, 0), body(50, 50), body(-20, 3)];
  assert.deepEqual(selectPresence(all, 0, 0), all);
});

test("beyond the limit the nearest to the camera's focus stay", () => {
  const all = Array.from({ length: MAX_PRESENCE + 20 }, (_, i) => body(i, 0));
  const chosen = selectPresence(all, 10, 0);
  assert.equal(chosen.length, MAX_PRESENCE);
  assert.ok(chosen.every(p => Math.abs(p.x - 10) <= MAX_PRESENCE));
  assert.ok(!chosen.some(p => p.x === MAX_PRESENCE + 19), "the farthest body is dropped");
});

test("an Operative outranks a Drone at the same distance", () => {
  const drones = Array.from({ length: 3 }, (_, i) => body(5, i));
  const operative = body(5.5, 0, 3);
  const chosen = selectPresence([...drones, operative], 0, 0, 2);
  assert.ok(chosen.includes(operative));
});
