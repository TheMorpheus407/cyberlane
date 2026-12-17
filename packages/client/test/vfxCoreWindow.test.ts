import assert from "node:assert/strict";
import test from "node:test";
import { coreDepthWindow } from "../src/game/vfxCoreWindow.ts";

test("the core depth window contains both extended poses and tracks whole pixel centres", () => {
  assert.deepEqual(coreDepthWindow([{ x: 90.4, y: 100, radius: 20 }, { x: 200, y: 104.4, radius: 12 }], 400, 300),
    { left: 46, bottom: 56, width: 192, height: 128 });
});

test("a partially visible operative keeps a clipped mask, an empty or offscreen view skips the pass", () => {
  assert.deepEqual(coreDepthWindow([{ x: -5, y: 5, radius: 14 }], 320, 200), { left: 0, bottom: 0, width: 64, height: 64 });
  assert.equal(coreDepthWindow([{ x: 400, y: 100, radius: 10 }], 320, 200), null);
  assert.equal(coreDepthWindow([], 320, 200), null);
});
