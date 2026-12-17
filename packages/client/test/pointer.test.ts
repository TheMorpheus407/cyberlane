import { test } from "node:test";
import assert from "node:assert/strict";
import { initialPointer, pointerPan, updatePointer } from "../src/game/pointer.ts";

function ready(enabled = true) {
  return updatePointer(initialPointer({ width: 1280, height: 720 }), { type: "context", available: true, enabled });
}

test("Pointer Lock starts where the player clicked and clamps relative motion at each viewport edge", () => {
  let state = updatePointer(ready(), { type: "absolute", point: { x: 90, y: 600 } });
  state = updatePointer(state, { type: "request" });
  assert.equal(state.phase, "requested");
  state = updatePointer(state, { type: "lock", locked: true });
  assert.deepEqual(state.position, { x: 90, y: 600 });
  assert.equal(state.phase, "locked");
  const locked = state;
  assert.equal(updatePointer(locked, { type: "absolute", point: { x: 0, y: 0 } }), locked);
  state = updatePointer(state, { type: "relative", point: { x: -3000, y: 3000 } });
  assert.deepEqual(state.position, { x: 0, y: 719 });
  assert.deepEqual(pointerPan(state, true), { x: -1, y: 1 });
  assert.deepEqual(pointerPan(state, false), { x: 0, y: 0 });
  state = updatePointer(state, { type: "relative", point: { x: 1, y: -20 } });
  assert.deepEqual(state.position, { x: 1, y: 699 });
  state = updatePointer(state, { type: "relative", point: { x: 3000, y: -3000 } });
  assert.deepEqual(pointerPan(state, true), { x: 1, y: -1 });
});

test("Focus loss and menu release invalidate an in-flight lock and leave capture ready for the next click", () => {
  let state = updatePointer(ready(), { type: "request" });
  state = updatePointer(state, { type: "context", available: false, enabled: true });
  assert.equal(state.phase, "releasing");
  state = updatePointer(state, { type: "lock", locked: true });
  assert.equal(state.phase, "releasing");
  assert.deepEqual(pointerPan(state, true), { x: 0, y: 0 });
  state = updatePointer(state, { type: "lock", locked: false });
  assert.equal(updatePointer(state, { type: "request" }), state);
  state = updatePointer(state, { type: "context", available: true, enabled: true });
  assert.equal(updatePointer(state, { type: "request" }).phase, "requested");
});

test("Production fallback after denial, browser Escape or disabling capture retains native pointer and edge panning", () => {
  let state = ready(false);
  assert.equal(updatePointer(state, { type: "request" }), state);
  state = updatePointer(state, { type: "absolute", point: { x: 1279, y: 350 } });
  assert.deepEqual(pointerPan(state, true), { x: 1, y: 0 });
  assert.deepEqual(pointerPan(updatePointer(state, { type: "leave" }), true), { x: 0, y: 0 });
  state = updatePointer(state, { type: "context", available: true, enabled: true });
  state = updatePointer(state, { type: "request" });
  assert.equal(updatePointer(state, { type: "error" }).phase, "free");
  state = updatePointer(state, { type: "lock", locked: true });
  state = updatePointer(state, { type: "resize", bounds: { width: 320, height: 240 } });
  assert.deepEqual(state.position, { x: 319, y: 239 });
  state = updatePointer(state, { type: "lock", locked: false });
  assert.equal(state.inside, false);
  assert.equal(state.phase, "free");
});
