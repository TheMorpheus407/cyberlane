import assert from "node:assert/strict";
import { test } from "node:test";
import { emptySlotMessage } from "../src/game/guide/emptySlotModel.ts";

test("the empty slot message points back to base when purchases are unavailable", () => {
  assert.equal(emptySlotMessage("Q", false, "P"), "Q empty · Return to base to buy");
});

test("the empty slot message shows the bound keys when purchases are available", () => {
  assert.equal(emptySlotMessage("Shift+J", true, "K"), "Shift+J empty · Buy in shop (K)");
});
