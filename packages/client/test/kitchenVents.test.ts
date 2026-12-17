import assert from "node:assert/strict";
import { test } from "node:test";
import { kitchenVents } from "../src/game/world/kitchenVents.ts";
import type { BuildingPlace } from "../src/game/world/buildings/layout.ts";

test("vapour follows the measured flue on the rotated cooking house and scales with the limiting plot axis", () => {
  const kitchen: BuildingPlace = {
    kind:"bao-corner", x:72, y:15, bottom:.79, width:10, depth:.4873*4, height:5, yaw:Math.PI/2,
  };
  const vents=kitchenVents([kitchen,{...kitchen,kind:"bench"}]);
  assert.equal(vents.length,1);
  const [socket]=vents;
  assert.ok(Math.abs(socket.x-(72+.0931*4))<.001);
  assert.ok(Math.abs(socket.y-(.79+.7822*4))<.001);
  assert.ok(Math.abs(socket.z-(15+.0613*4))<.001);
  assert.notEqual(socket.channel,kitchenVents([{...kitchen,kind:"bao"}])[0].channel);
});
