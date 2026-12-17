// What a script draws for its own player: checked and capped by the host, handed to the embedder next to the
// commands, and never part of them. Nothing of it reaches the rules core, so the match and its hash are the same
// with drawings and without.
import assert from "node:assert/strict";
import { test } from "node:test";
import { hashWorld } from "@cyberlane/sim";
import { operative, place, run, scene } from "../../sim/test/helpers.ts";
import type { Drawing } from "../src/draw.ts";
import { DRAW_COLORS, DRAW_LIMITS, readDraws } from "../src/draw.ts";
import { hostFor, windowFor } from "./helpers.ts";

function duel(): ReturnType<typeof scene> {
  const s = scene();
  place(s, operative(s, 0), 36, 20);
  place(s, operative(s, 2), 40, 20);
  place(s, operative(s, 1), 12, 20);
  place(s, operative(s, 3), 68, 20);
  run(s, 3);
  return s;
}

test("draw: shapes, anchors, colours and lifetimes are read as given, within their limits", () => {
  const { ops, malformed, tooMany } = readDraws([
    { kind: "text", text: "ENGAGE\nnow" + "!".repeat(50), at: { screen: "top" }, color: "red", seconds: 2, key: "mode" },
    { kind: "ring", at: { unit: 7 }, radius: 99, color: "#A0B0C0" },
    { kind: "line", at: { x: 1, y: 2 }, to: { unit: 9 }, color: "pink", seconds: 60 },
    { kind: "marker", at: { unit: 9 }, seconds: 0 },
    { kind: "clear", key: "mode" },
  ], 300, 30);
  assert.equal(malformed + tooMany, 0);
  const [text, ring, line, marker, clear] = ops as Drawing[];
  assert.equal(text.text, "ENGAGE now" + "!".repeat(30), "40 characters, a line break becomes a space");
  assert.deepEqual([text.at, text.color, text.until, text.key], [{ screen: "top" }, DRAW_COLORS.red, 360, "mode"]);
  assert.deepEqual([ring.at, ring.radius, ring.color, ring.until], [{ unit: 7 }, DRAW_LIMITS.radius, "#a0b0c0", 315]);
  assert.deepEqual([line.at, line.to, line.color, line.until], [{ x: 1, y: 2 }, { unit: 9 }, DRAW_COLORS.white, 300 + DRAW_LIMITS.seconds * 30]);
  assert.equal(marker.until, 303, "a tenth of a second at least");
  assert.deepEqual(clear, { kind: "clear", key: "mode" });
});

test("draw: malformed drawings are refused, and a window passes at most twelve new ones", () => {
  const bad = readDraws([
    { kind: "ring", at: { x: 1, y: 2 }, radius: -1 },
    { kind: "marker", at: { x: 1, y: 2 } },
    { kind: "ring", at: { screen: "top" }, radius: 3 },
    { kind: "text", at: { screen: "left" }, text: "x" },
    { kind: "blink", at: { unit: 1 } },
    "ring",
  ], 0, 30);
  assert.deepEqual([bad.ops.length, bad.malformed], [0, 6]);
  const many = readDraws([...Array.from({ length: 20 }, () => ({ kind: "ring", at: { unit: 1 }, radius: 2 })), { kind: "clear", key: null }], 0, 30);
  assert.deepEqual([many.ops.length, many.tooMany], [DRAW_LIMITS.perWindow + 1, 20 - DRAW_LIMITS.perWindow]);
  assert.equal(many.ops.at(-1)?.kind, "clear", "a clear always passes");
});

const DRAWS = `local cl = require("cyberlane")
function on_window(view)
  local me = view.self
  local foe = cl.enemies("operative")[1]
  cl.draw_ring(me, me.attackRange, { key = "range", color = "cyan" })
  cl.draw_marker(foe, { key = "target", color = "red" })
  cl.draw_line(me, foe)
  cl.draw_text("ENGAGE", "top", { key = "mode", seconds = 1 })
  cl.draw_text("mine", { x = me.x, y = me.y })
  cl.draw_clear("nothing")
  for i = 1, 10 do cl.draw_ring({ x = 1, y = i }, 1) end
  local ok1, e1 = pcall(cl.draw_ring, me, nil)
  local ok2, e2 = pcall(cl.draw_text, "x", "left")
  print("bad", ok1, e1, ok2, e2, (pcall(cl.draw_marker, nil)))
end
function on_event(ev) if ev.type == "blocked" then print(ev.command, ev.reason) end end`;

test("draw: a script's drawings come out next to its commands at every level, and the extra ones are reported", async () => {
  const s = duel();
  const log: string[] = [];
  const host = await hostFor(s, 0, DRAWS, { log, level: "base" });
  host.setSwitch("movement", false);
  const r = windowFor(s, host, 0);
  assert.equal(host.haltReason, null, host.haltReason?.detail);
  assert.equal(r.commands.length, 0);
  assert.equal(r.draws.filter((d) => d.kind !== "clear").length, DRAW_LIMITS.perWindow);
  assert.deepEqual(r.draws.slice(0, 6).map((d) => d.kind), ["ring", "marker", "line", "text", "text", "clear"]);
  assert.match(log[0], /^bad\tfalse\t.*radius must be a number\tfalse\t.*must be a unit, its handle or a point.*\tfalse$/);
  windowFor(s, host, 0);
  assert.ok(log.includes("draw\ttooMany"), log.join(" | "));
  host.setPaused(true);
  assert.deepEqual(windowFor(s, host, 0).draws, [], "a paused script draws nothing");
});

test("draw: the match is the same with drawings and without", async () => {
  const plain = duel();
  const drawn = duel();
  const quiet = await hostFor(plain, 0, `local cl = require("cyberlane") function on_window(v) cl.move(v.self.x + 1, v.self.y) end`);
  const busy = await hostFor(drawn, 0, `local cl = require("cyberlane") function on_window(v) cl.move(v.self.x + 1, v.self.y) cl.draw_ring(v.self, 5) cl.draw_text("x", "center") end`);
  for (let w = 0; w < 10; w++) {
    assert.deepEqual(windowFor(drawn, busy, 0).commands, windowFor(plain, quiet, 0).commands);
    run(plain, 3);
    run(drawn, 3);
  }
  assert.equal(hashWorld(drawn.world), hashWorld(plain.world));
});
