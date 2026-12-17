import assert from "node:assert/strict";
import test from "node:test";
import type { ViewEvent } from "@cyberlane/protocol";
import { droneLastHitReward, lastHitCreditDestination } from "../src/game/vfxLastHitModel.ts";

test("only confirmed paid Drone last hits have a HUD reward", () => {
  const hit: Extract<ViewEvent, { type: "lastHit" }> = {
    type: "lastHit", kind: "drone", tick: 30, target: 11, subtype: "melee", denied: false, credits: 20,
  };
  assert.equal(droneLastHitReward(hit), 20);
  assert.equal(droneLastHitReward({ ...hit, target: null }), 20);
  assert.equal(droneLastHitReward({ ...hit, denied: true }), null);
  assert.equal(droneLastHitReward({ ...hit, credits: 0 }), null);
  assert.equal(droneLastHitReward({ ...hit, kind: "neutral" }), null);
});

test("a reward uses the full viewport bounds, including points the camera accepts beyond the edge", () => {
  for (const [width, height] of [[1280, 720], [1920, 1080]]) {
    const point = { x: width - 1, y: height - 1, visible: true };
    assert.equal(lastHitCreditDestination(point, width, height), "world");
    for (const offscreen of [{ ...point, x: width }, { ...point, y: height }, { ...point, x: -1 }, { ...point, y: -1 },
      { ...point, visible: false }, null]) {
      assert.equal(lastHitCreditDestination(offscreen, width, height), "balance");
    }
  }
});
