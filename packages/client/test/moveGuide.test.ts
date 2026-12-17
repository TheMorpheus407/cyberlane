import assert from "node:assert/strict";
import test from "node:test";
import { MoveGuideModel, moveGuideAnchor } from "../src/game/guide/moveGuideModel.ts";

const self = { alive: true, radius: 0.65 };
const position = { x: 10, y: 25 };

test("the hint follows the drawn Operative and clears the ground ring", () => {
  const anchor = moveGuideAnchor(self, position, true);
  assert.ok(anchor);
  assert.equal(anchor.x, position.x);
  assert.ok(anchor.y > position.y + self.radius);
});

test("the hint needs an open field and a live Operative", () => {
  assert.equal(moveGuideAnchor(self, position, false), null);
  assert.equal(moveGuideAnchor({ ...self, alive: false }, position, true), null);
});

const route = [12, 25.2, 13.004, 25];
const walking = { ...position, x: 10.5, alive: true, attackMove: null, order: "move" as const, route: [13, 25] };
const view = { tick: 126, self: walking, events: [] };

test("the guide waits for a server step on the acknowledged route", () => {
  const guide = new MoveGuideModel();
  guide.ordered(4, route);
  assert.equal(guide.observe(position, view), false);
  guide.ack(4, 123, 1);
  assert.equal(guide.observe(position, { ...view, tick: 123 }), false);
  assert.equal(guide.observe(position, { ...view, self: { ...walking, ...position } }), false);
  assert.equal(guide.observe(position, view), true);
});

test("even a walk that finishes between views completes the guide", () => {
  const guide = new MoveGuideModel();
  guide.ordered(4, [10.2, 25]);
  guide.ack(4, 123, 1);
  assert.equal(guide.observe(position, { ...view, self: { ...walking, x: 10.2, order: "none", route: [] } }), true);
});

test("a different order or a server refusal cannot complete the guide", () => {
  const guide = new MoveGuideModel();
  assert.equal(guide.observe(position, view), false);
  guide.ordered(4, route);
  guide.ack(4, 123, 1);
  assert.equal(guide.observe(position, { ...view, self: { ...walking, route: [20, 25] } }), false);
  assert.equal(guide.observe(position, view), false);

  guide.ordered(5, route);
  guide.ack(5, 123, 2);
  const refusal = { type: "rejected", tick: 123, seq: 2, command: "move", reason: "unreachable" } as const;
  assert.equal(guide.observe(position, { ...view, events: [refusal] }), false);
  assert.equal(guide.observe(position, view), false);
});

test("an acknowledged click that stays at the same point leaves the guide incomplete", () => {
  const guide = new MoveGuideModel();
  guide.ordered(4, [position.x, position.y]);
  guide.ack(4, 123, 1);
  assert.equal(guide.observe(position, { ...view, self: { ...walking, ...position, order: "none", route: [] } }), false);
});
