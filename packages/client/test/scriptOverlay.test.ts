import assert from "node:assert/strict";
import { test } from "node:test";
import type { Drawing } from "@cyberlane/script-host/draw";
import { DRAW_LIMITS } from "@cyberlane/script-host/draw";
import { ScriptOverlay } from "../src/scripts/overlayModel.ts";

const ring = (key: string | null, until: number, unit = 1): Drawing => ({ kind: "ring", key, at: { unit }, radius: 6, color: "#4fd8ff", until });
const units = new Map([[1, { x: 10, y: 20, radius: 0.5 }], [2, { x: 14, y: 20, radius: 0.5 }]]);
const body = (id: number) => units.get(id) ?? null;

test("script overlay: a key replaces, a clear removes, time runs out, and the oldest gives way beyond the cap", () => {
  const o = new ScriptOverlay();
  o.apply([ring("range", 10), ring("range", 12), ring(null, 11), { kind: "text", key: "mode", at: { screen: "top" }, text: "ENGAGE", color: "#ff5a5a", until: 12 }]);
  assert.equal(o.size, 3, "the second range ring replaced the first");
  const f = o.frame(10, body);
  assert.deepEqual(f.ground.map((g) => g.shape), [{ kind: "range", x: 10, y: 20, radius: 6 }, { kind: "range", x: 10, y: 20, radius: 6 }]);
  assert.deepEqual(f.texts, [{ text: "ENGAGE", color: "#ff5a5a", screen: "top", x: 0, y: 0 }]);
  assert.equal(o.frame(11, body).ground.length, 1, "the unkeyed ring's time is over");
  o.apply([{ kind: "clear", key: "mode" }]);
  assert.equal(o.frame(11, body).texts.length, 0);
  o.apply([{ kind: "clear", key: null }]);
  assert.equal(o.size, 0);
  o.apply(Array.from({ length: DRAW_LIMITS.live + 5 }, (_, i) => ring(null, 100 + i)));
  assert.equal(o.size, DRAW_LIMITS.live);
  assert.equal(o.frame(104, body).ground.length, DRAW_LIMITS.live, "the five oldest went first");
  o.clear();
  assert.equal(o.frame(0, body).ground.length, 0);
});

test("script overlay: drawings follow their unit, wait while it is out of sight, and become hologram outlines", () => {
  const o = new ScriptOverlay();
  o.apply([
    { kind: "marker", key: null, at: { unit: 2 }, color: "#ff5a5a", until: 50 },
    { kind: "line", key: null, at: { unit: 1 }, to: { unit: 2 }, color: "#ffe066", until: 50 },
    { kind: "line", key: null, at: { unit: 1 }, to: { x: 10, y: 20 }, color: "#ffe066", until: 50 },
    { kind: "text", key: null, at: { unit: 1 }, text: "me", color: "#f2f4f8", until: 50 },
    { kind: "ring", key: null, at: { unit: 3 }, radius: 2, color: "#f2f4f8", until: 50 },
  ]);
  const f = o.frame(0, body);
  assert.deepEqual(f.ground, [
    { shape: { kind: "target", x: 14, y: 20, radius: 0.5 }, color: 0xff5a5a },
    { shape: { kind: "line", x: 10, y: 20, dx: 1, dy: 0, length: 4, width: 0.12 }, color: 0xffe066 },
  ], "a line of no length and a ring on a unit out of sight are not drawn");
  assert.deepEqual(f.texts, [{ text: "me", color: "#f2f4f8", screen: null, x: 10, y: 21.4 }], "under the unit's ring");
  units.set(3, { x: 1, y: 1, radius: 0.5 });
  assert.equal(o.frame(0, body).ground.length, 3, "the ring appears when its unit is seen again");
  units.delete(3);
});
