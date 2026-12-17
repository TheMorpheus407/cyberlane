import assert from "node:assert/strict";
import test from "node:test";
import type { Field } from "../src/game/world/fields.ts";
import { foregroundBank } from "../src/game/world/foregroundBank.ts";

const width=32, step=.5;
const walk:Field={
  cols:width,rows:width,step,range:2.5,
  d:Float32Array.from({length:width*width},(_,i)=>Math.max(-2.5,Math.min(2.5,(Math.floor(i/width)+.5)*step-8))),
};

test("only foreground banks request a silhouette and small units retain their shorter reach",() => {
  assert.equal(foregroundBank(walk,8,4,8,22,4.6),true);
  assert.equal(foregroundBank(walk,8,4,8,22,1.3),false);
  assert.equal(foregroundBank(walk,8,7.4,8,22,1.3),true);
  assert.equal(foregroundBank(walk,8,7.4,8,0,4.6),false);
  assert.equal(foregroundBank(walk,8,2,8,22,4.6),false);
});
