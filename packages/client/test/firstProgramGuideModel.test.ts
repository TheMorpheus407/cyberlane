import assert from "node:assert/strict";
import { test } from "node:test";
import { firstProgramGuideState } from "../src/game/guide/firstProgramGuideModel.ts";
import { STARTERS } from "../src/shop/starters.ts";

const atBase = { inBase: true, build: { augments: {}, programs: [] } };

test("first Program guidance is available in base before a move or purchase", () => {
  assert.equal(firstProgramGuideState("waiting", atBase), "available");
  const upgraded = { ...atBase, build: { augments: { weapon: 1 }, programs: [] } };
  assert.equal(firstProgramGuideState("available", upgraded), "available");
});

test("the first Program ends guidance even if the player removes it later", () => {
  const bought = { ...atBase, build: { augments: {}, programs: [STARTERS[0]] } };
  const state = firstProgramGuideState("available", bought);
  assert.equal(state, "finished");
  assert.equal(firstProgramGuideState(state, atBase), "finished");
  assert.equal(firstProgramGuideState("waiting", bought), "finished");
});

test("leaving the base ends guidance for the match", () => {
  const state = firstProgramGuideState("available", { ...atBase, inBase: false });
  assert.equal(state, "finished");
  assert.equal(firstProgramGuideState(state, atBase), "finished");
});
