import assert from "node:assert/strict";
import test from "node:test";
import {
  clearOfTransients, layoutTransients, type TransientItem, type TransientSurface,
} from "../src/game/hud/transientLayoutModel.ts";

function visible(items: TransientItem[], surface: TransientSurface = "match"): TransientItem[] {
  return [...layoutTransients(new Set(items), surface)];
}

test("transient slots stack from the permanent HUD toward the field", () => {
  assert.deepEqual(visible([
    "killFeed", "captions", "relay", "toast", "upperCues", "lowerCues", "firstProgram", "threats", "move", "banner",
  ]), [
    "threats", "banner", "upperCues", "move", "toast", "lowerCues", "captions", "killFeed",
  ]);
});

test("instructions yield to the current action and upgrade details wait behind captions", () => {
  assert.deepEqual(visible(["firstCast", "move", "firstProgram", "followLane", "programTip"]), ["firstCast"]);
  assert.deepEqual(visible(["move", "firstProgram", "followLane", "programTip", "captions"]), ["move", "captions"]);
  assert.deepEqual(visible(["firstProgram", "followLane", "programTip"]), ["firstProgram", "programTip"]);
  assert.deepEqual(visible(["followLane", "relay", "programTip"]), ["relay", "followLane", "programTip"]);
});

test("modal surfaces suppress match text and the result retains active speech", () => {
  const active: TransientItem[] = ["captions", "move", "threats", "toast", "killFeed", "banner", "leftCues"];
  assert.deepEqual(visible(active, "modal"), []);
  assert.deepEqual(visible(active, "result"), ["captions"]);
  assert.deepEqual(visible(["banner", "rightCues"], "result"), []);
  assert.deepEqual(visible(["captions", "rightCues"]), ["captions", "rightCues"]);
});

test("ground hints keep their anchor only when their label clears occupied slots", () => {
  const taken = [{ left: 100, top: 100, right: 200, bottom: 140 }];
  assert.ok(clearOfTransients({ left: 120, top: 140, right: 160, bottom: 160 }, taken));
  assert.ok(clearOfTransients({ left: 200, top: 110, right: 230, bottom: 125 }, taken));
  assert.ok(!clearOfTransients({ left: 140, top: 138, right: 180, bottom: 160 }, taken));
  assert.ok(!clearOfTransients({ left: 80, top: 80, right: 220, bottom: 160 }, taken));
});
