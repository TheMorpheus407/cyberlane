import assert from "node:assert/strict";
import { test } from "node:test";
import type { ProgramStateView } from "@cyberlane/protocol";
import { scene } from "../../sim/test/helpers.ts";
import { chargeWaitModel } from "../src/game/guide/chargeWaitModel.ts";
import { ProgramBook } from "../src/programs/model.ts";
import { STARTERS } from "../src/shop/starters.ts";

const book = new ProgramBook(scene({ teamSize: 1 }).ctx.balance);
const needle = book.info(STARTERS[0]);
assert.ok(needle);

const empty: ProgramStateView = { id: needle.id, charges: 0, maxCharges: 1, fill: 0, stage: 0, stageTicksLeft: 0, on: false };

test("Needle's empty slot and refusal share the time left on the confirmed charge", () => {
  assert.deepEqual(chargeWaitModel(needle, empty, [], 30), { label: "16s", message: "Needle ready in 16s" });
  assert.equal(chargeWaitModel(needle, { ...empty, fill: .06 }, [], 30)?.label, "15s");
  assert.equal(chargeWaitModel(needle, { ...empty, fill: .753 }, [], 30)?.label, "4s");
  assert.equal(chargeWaitModel(needle, { ...empty, fill: .999 }, [], 30)?.label, "1s");
  assert.equal(chargeWaitModel(needle, { ...empty, charges: 1 }, [], 30), null);
});

test("only unconditional recharge sources give the player a countdown", () => {
  const root = needle.def.root;
  assert.ok(root && typeof root === "object");
  const def = {
    ...needle.def,
    root: { ...root, charges: { block: "act.charges", max: 1, sources: [{ block: "rch.hit", count: 3 }] } },
  };
  const onHit = book.info(def);
  assert.ok(onHit);
  assert.equal(chargeWaitModel(onHit, empty, [], 30), null);
  assert.equal(chargeWaitModel(needle, undefined, [], 30), null);
});

test("recharge bonuses shorten the prediction only for their remaining duration", () => {
  const boost = { kind: "buff", name: "recharge", value: .5, ticksLeft: 120, hostile: false };
  assert.equal(chargeWaitModel(needle, empty, [boost], 30)?.label, "14s");
  assert.equal(chargeWaitModel(needle, empty, [{ ...boost, ticksLeft: null }], 30)?.label, "11s");
});
