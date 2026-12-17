// Pure tests for Uplink channel duration lookup (straight from rules, never hard-coded) and
// UplinkTracker lifecycle (progress, anticipation, break, depart/arrive, enemy fog-vanish, death break).
import assert from "node:assert/strict";
import { test } from "node:test";
import { UPLINK } from "@cyberlane/botclient";
import type { ProgramDef } from "@cyberlane/sim";
import { scene } from "../../sim/test/helpers.ts";
import { ProgramBook } from "../src/programs/model.ts";
import { channelDurationSeconds } from "../src/game/uplink.ts";
import { UplinkTracker, uplinkAnticipationWindow, type UplinkUnitSample } from "../src/game/uplinkState.ts";

function sample(overrides: Partial<UplinkUnitSample> = {}): UplinkUnitSample {
  return {
    id: 1,
    figureId: "sudo",
    teamColor: 0xff4f9a,
    enemy: false,
    own: true,
    alive: true,
    x: 110,
    y: 26,
    channeling: true,
    totalSeconds: 5,
    remainingSeconds: 5,
    ...overrides,
  };
}

test("channelDurationSeconds reads exact rules channel length (never hard-coded)", () => {
  const s = scene({ uplink: true });
  const book = new ProgramBook(s.ctx.balance);
  assert.equal(channelDurationSeconds(book.uplink), 4);
  const fastRecall: ProgramDef = {
    ...(JSON.parse(JSON.stringify(UPLINK)) as ProgramDef),
    id: "fast-recall",
    root: {
      ...(JSON.parse(JSON.stringify(UPLINK.root)) as Record<string, unknown>),
      seconds: 2.5,
    } as ProgramDef["root"],
  };
  assert.equal(channelDurationSeconds(book.info(fastRecall)), 2.5);
  assert.equal(channelDurationSeconds(null), 0);
});

test("UplinkTracker: progress and anticipation follow rule duration, and teleport emits depart + arrive bursts", () => {
  const tr = new UplinkTracker();
  const t0 = tr.update(1.0, [sample({ totalSeconds: 4, remainingSeconds: 4 })]);
  assert.deepEqual(t0.map((e) => e.kind), ["start"]);
  assert.equal(tr.channels[0].active, true);
  assert.equal(tr.channels[0].progress, 0);
  assert.equal(tr.channels[0].anticipation, 0);

  // Mid-channel: progress is exact fraction from rules.
  tr.update(3.0, [sample({ totalSeconds: 4, remainingSeconds: 2 })]);
  assert.ok(Math.abs(tr.channels[0].progress - 0.5) < 1e-6);
  assert.equal(tr.channels[0].anticipation, 0);

  // Final anticipation window before snap.
  const win = uplinkAnticipationWindow(4);
  tr.update(4.8, [sample({ totalSeconds: 4, remainingSeconds: win * 0.5 })]);
  assert.ok(Math.abs(tr.channels[0].anticipation - 0.5) < 1e-6);

  // Completed teleport from lane (110, 26) to base (18, 75).
  const done = tr.update(5.0, [sample({ x: 18, y: 75, channeling: false, remainingSeconds: 0 })]);
  assert.deepEqual(done.map((e) => [e.kind, e.x, e.y]), [
    ["depart", 110, 26],
    ["arrive", 18, 75],
  ]);
  assert.equal(tr.channels[0].active, false);
  const activeBursts = tr.bursts.filter((b) => b.active).map((b) => b.kind).sort();
  assert.deepEqual(activeBursts, ["arrive", "depart"]);

  // Bursts expire cleanly with zero leaks.
  tr.update(6.0, [sample({ x: 18, y: 75, channeling: false })]);
  assert.equal(tr.bursts.filter((b) => b.active).length, 0);
});

test("UplinkTracker: interrupt/cancel emits break burst; enemy fog vanish near completion emits depart only", () => {
  const tr = new UplinkTracker();
  // Own Uplink interrupted at 40% progress while still standing at lane spot.
  tr.update(1.0, [sample({ remainingSeconds: 5 })]);
  tr.update(3.0, [sample({ remainingSeconds: 3 })]);
  const brk = tr.update(3.1, [sample({ channeling: false, broken: true, remainingSeconds: 2.9 })]);
  assert.deepEqual(brk.map((e) => e.kind), ["break"]);
  const b0 = tr.bursts.find((b) => b.active);
  assert.ok(b0 && b0.kind === "break" && Math.abs(b0.progressAtEnd - 0.4) < 1e-6);

  // Enemy completes Uplink and vanishes into fog of war near remainingSeconds = 0 -> depart burst where they stood, no arrive leak!
  tr.update(10.0, [sample({ id: 9, enemy: true, own: false, x: 130, y: 26, remainingSeconds: 5 })]);
  tr.update(14.8, [sample({ id: 9, enemy: true, own: false, x: 130, y: 26, remainingSeconds: 0.15 })]);
  const fogDepart = tr.update(15.0, []);
  assert.deepEqual(fogDepart.map((e) => [e.kind, e.x, e.y]), [["depart", 130, 26]]);

  // Enemy lost to fog mid-channel (3.5 s left) does NOT falsely emit depart or break.
  tr.update(20.0, [sample({ id: 10, enemy: true, own: false, x: 135, y: 26, remainingSeconds: 3.5 })]);
  assert.deepEqual(tr.update(20.1, []), []);

  // Enemy killed mid-channel (noteDeath) emits break at their spot.
  tr.update(25.0, [sample({ id: 11, enemy: true, own: false, x: 140, y: 26, remainingSeconds: 3.0 })]);
  tr.noteDeath(11);
  assert.deepEqual(tr.update(25.1, []).map((e) => e.kind), ["break"]);
});
