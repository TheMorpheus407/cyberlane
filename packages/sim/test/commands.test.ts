import assert from "node:assert/strict";
import { test } from "node:test";
import { currentWindow, isWellFormed, resubmitEnvelope, submitCommand } from "../src/index.ts";
import { aliasFor, hit, operative, place, privateEvents, run, runUntilApplied, scene, send } from "./helpers.ts";

test("commands: buffered on arrival, applied together at the next window boundary", () => {
  const s = scene({ windowTicks: 3 });
  const a = operative(s, 0);
  place(s, a, 20, 24);
  run(s, 1);
  send(s, 0, { type: "move", x: 40, y: 24 });
  assert.equal(s.world.commandBuffer.length, 1);
  run(s, 2);
  assert.equal(a.order, 0, "ticks 1 and 2: still buffered");
  assert.equal(a.x, 20);
  run(s, 1);
  assert.equal(a.order, 1, "applied at the boundary at tick 3");
  assert.ok(a.x > 20);
  assert.equal(s.world.commandBuffer.length, 0);
});

test("commands: the window length comes from the mode", () => {
  const s = scene({ windowTicks: 8 });
  const a = operative(s, 0);
  place(s, a, 20, 24);
  send(s, 0, { type: "move", x: 40, y: 24 });
  run(s, 8);
  assert.equal(a.x, 20, "a command of window 0 waits for the boundary at tick 8");
  run(s, 1);
  assert.ok(a.x > 20);
  assert.equal(currentWindow(s.ctx, s.world), 1);
});

test("commands: envelopes carry seat, sequence number and window", () => {
  const s = scene();
  const first = submitCommand(s.ctx, s.world, 2, { type: "stop" });
  const second = submitCommand(s.ctx, s.world, 2, { type: "move", x: 1, y: 2 });
  run(s, 4);
  const third = submitCommand(s.ctx, s.world, 2, { type: "stop" });
  assert.deepEqual(first, { seat: 2, seq: 0, window: 0, cmd: { type: "stop" } });
  assert.equal(second?.seq, 1);
  assert.deepEqual([third?.seq, third?.window], [2, 1]);
});

test("commands: one movement and one action per player and window, the later one replaces the earlier", () => {
  const s = scene();
  const a = operative(s, 0);
  const enemy = operative(s, 2);
  place(s, a, 30, 24);
  place(s, enemy, 34, 24);
  send(s, 0, { type: "move", x: 20, y: 24 });
  send(s, 0, { type: "move", x: 44, y: 24 });
  runUntilApplied(s);
  run(s, 10);
  assert.ok(a.x > 30, "the second move replaced the first");

  // A movement command and an action in the same window: both take effect, the action last.
  send(s, 0, { type: "attack", target: aliasFor(s, 0, enemy) });
  send(s, 0, { type: "move", x: 20, y: 24 });
  runUntilApplied(s);
  assert.equal(a.order, 2);
  assert.equal(a.targetId, enemy.id);
});

test("commands: applied in seat order, whatever order they arrived in", () => {
  const s = scene();
  send(s, 3, { type: "commit", build: { augments: { weapon: 1 } } });
  send(s, 1, { type: "commit", build: { augments: { weapon: 1 } } });
  send(s, 2, { type: "commit", build: { augments: { weapon: 1 } } });
  send(s, 0, { type: "commit", build: { augments: { weapon: 1 } } });
  runUntilApplied(s);
  const seats = s.world.events.filter((e) => e.type === "purchase").map((e) => (e.type === "purchase" ? e.seat : -1));
  assert.deepEqual(seats, [0, 1, 2, 3]);
});

test("commands: malformed input is dropped and reported to the sender only", () => {
  const s = scene();
  assert.equal(isWellFormed({ type: "move", x: 1, y: 2 }), true);
  for (const bad of [null, 5, "move", {}, { type: "fly" }, { type: "move", x: "1", y: 2 }, { type: "move", x: NaN, y: 0 },
    { type: "move", x: Infinity, y: 0 }, { type: "attack" }, { type: "attack", target: 3, allowOwn: "yes" }, { type: "commit" }]) {
    assert.equal(isWellFormed(bad), false, JSON.stringify(bad));
    assert.equal(submitCommand(s.ctx, s.world, 0, bad), null);
  }
  assert.equal(s.world.commandBuffer.length, 0);
  assert.ok(privateEvents(s, 0, "rejected").every((e) => e.reason === "malformed"));
  assert.equal(privateEvents(s, 1, "rejected").length, 0);
  assert.equal(submitCommand(s.ctx, s.world, 9, { type: "stop" }), null, "unknown seat");
});

test("commands: a seat cannot flood the buffer", () => {
  const s = scene();
  let accepted = 0;
  for (let i = 0; i < 100; i++) if (send(s, 0, { type: "stop" })) accepted++;
  assert.equal(accepted, 16);
  assert.equal(send(s, 1, { type: "stop" }), true, "other seats are unaffected");
});

test("commands: rule checks happen when a command is applied", () => {
  const s = scene();
  const a = operative(s, 0);
  place(s, a, 40, 20);
  send(s, 0, { type: "move", x: 5, y: 38 });
  runUntilApplied(s);
  assert.equal(privateEvents(s, 0, "rejected")[0].reason, "unreachable");
  send(s, 0, { type: "attack", target: 9999 });
  runUntilApplied(s);
  assert.equal(privateEvents(s, 0, "rejected")[0].reason, "notVisible");
  hit(s, a, 9999, operative(s, 2));
  run(s, 1);
  send(s, 0, { type: "stop" });
  runUntilApplied(s);
  assert.equal(privateEvents(s, 0, "rejected")[0].reason, "dead");
});

test("commands: stop ends the current order", () => {
  const s = scene();
  const a = operative(s, 0);
  place(s, a, 20, 24);
  send(s, 0, { type: "move", x: 60, y: 24 });
  runUntilApplied(s);
  run(s, 20);
  send(s, 0, { type: "stop" });
  runUntilApplied(s);
  const x = a.x;
  run(s, 30);
  assert.equal(a.x, x);
  assert.equal(a.order, 0);
});

test("commands: a recorded envelope can be fed back in its window, and only there", () => {
  const s = scene();
  const env = submitCommand(s.ctx, s.world, 1, { type: "move", x: 30, y: 22 });
  assert.ok(env);
  const t = scene();
  resubmitEnvelope(t.ctx, t.world, env);
  assert.deepEqual(t.world.commandBuffer, [env]);
  assert.equal(t.world.players[1].nextSeq, 1);
  run(t, 3);
  assert.throws(() => resubmitEnvelope(t.ctx, t.world, env), /offered in window 1/);
});
