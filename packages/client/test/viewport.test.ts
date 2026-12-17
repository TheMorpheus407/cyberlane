import assert from "node:assert/strict";
import test from "node:test";
import { viewportModel } from "../src/game/viewportModel.ts";

test("returning from a larger fullscreen surface restores the windowed viewport", () => {
  const windowed = viewportModel(1280, 720, 1, false);
  assert.deepEqual(windowed, { width: 1280, height: 720, aspect: 16 / 9, pixelRatio: 1, bufferWidth: 1280, bufferHeight: 720 });
  const fullscreen = viewportModel(1920, 1200, 3, false);
  assert.deepEqual(fullscreen, { width: 1920, height: 1200, aspect: 1.6, pixelRatio: 2, bufferWidth: 3840, bufferHeight: 2400 });
  assert.deepEqual(viewportModel(1280, 720, 1, false), windowed);
});

test("software rendering keeps CSS dimensions and floors only the drawing buffer", () => {
  assert.deepEqual(viewportModel(1279, 721, 2, true), {
    width: 1279, height: 721, aspect: 1279 / 721, pixelRatio: 0.75, bufferWidth: 959, bufferHeight: 540,
  });
  assert.equal(viewportModel(0, 0, 1, false).aspect, 1);
});
