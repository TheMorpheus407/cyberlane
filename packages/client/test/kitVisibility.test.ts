import assert from "node:assert/strict";
import { test } from "node:test";
import { pictureMesh } from "../src/game/world/kitVisibility.ts";
import { castingKit, repeatingKit } from "../src/game/world/kitDelivery.ts";

test("nothing of a batch draws in the picture when it is out of view", () => {
  assert.equal(pictureMesh(false, false, 3, 9), "none");
  assert.equal(pictureMesh(false, true, 3, 9), "none");
});

test("a unique prop is the full mesh in the picture whenever it is in view, however far", () => {
  assert.equal(pictureMesh(true, false, 2, 9), "full");
  assert.equal(pictureMesh(true, false, 40, 9), "full");
});

test("a repeating piece is the full mesh only inside the near field and its far mesh beyond it", () => {
  assert.equal(pictureMesh(true, true, 8.9, 9), "full");
  assert.equal(pictureMesh(true, true, 9, 9), "far");
  // A near field of nothing: the far mesh everywhere.
  assert.equal(pictureMesh(true, true, 0, 0), "far");
});

test("every casting of the street's edges is a repeating piece; signs, lamps and machines are not", () => {
  for (const part of castingKit) assert.ok(repeatingKit.has(part), part);
  for (const part of ["street_lamp_neon", "sign_bao", "shop_terminal", "respawn_cradle", "vending_glow"]) assert.ok(!repeatingKit.has(part), part);
});
