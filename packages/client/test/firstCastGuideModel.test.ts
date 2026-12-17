import assert from "node:assert/strict";
import { test } from "node:test";
import { firstCastGuideModel } from "../src/game/guide/firstCastGuideModel.ts";

test("the first cast cue is tied to the live preview and can return after cancellation", () => {
  const label = () => "Q";
  assert.deepEqual(firstCastGuideModel(false, 0, label), { column: 0, key: "Q" });
  assert.equal(firstCastGuideModel(false, null, label), null);
  assert.deepEqual(firstCastGuideModel(false, 0, label), { column: 0, key: "Q" });
});

test("the cue follows the aimed slot and names the actual key to release", () => {
  assert.deepEqual(firstCastGuideModel(false, 19, (action) => {
    assert.equal(action, "program20");
    return "Shift+J";
  }), { column: 7, key: "J" });
});

test("the cue stays off when an earlier cast has been confirmed", () => {
  assert.equal(firstCastGuideModel(true, 0, () => "Q"), null);
});
