import assert from "node:assert/strict";
import { test } from "node:test";
import type { ZoneView } from "@cyberlane/protocol";
import { stopsViewer, wallMarks } from "../src/game/wallMarks.ts";

function segment(stopsMove: ZoneView["stopsMove"], stopsShots: ZoneView["stopsShots"]): ZoneView {
  return { id: 1, kind: "wall", team: "A", x: 10, y: 10, radius: 0.65, ticksLeft: 90, follows: false, stopsMove, stopsShots, sourceId: null, program: null };
}

test("a field object stops the viewer when it stops everyone, or the enemy and the viewer is the enemy", () => {
  assert.equal(stopsViewer("none", "A", "B"), false);
  assert.equal(stopsViewer("all", "A", "A"), true);
  assert.equal(stopsViewer("enemy", "A", "A"), false);
  assert.equal(stopsViewer("enemy", "A", "B"), true);
});

test("the wall from before the ruling gets no mark; a passable segment and a shot-stopping one each get theirs", () => {
  assert.deepEqual(wallMarks(segment("all", "none"), 10, 10, "B"), []);
  const owner = wallMarks(segment("enemy", "enemy"), 10, 10, "A");
  assert.equal(owner.length, 1, "the owner walks and shoots through: one pale ring");
  assert.ok((owner[0].style.opacity ?? 1) < 0.5);
  const enemy = wallMarks(segment("enemy", "enemy"), 10, 10, "B");
  assert.equal(enemy.length, 1, "the enemy is stopped and so are their shots: the shot ring alone");
  assert.equal(enemy[0].style.look, "tech");
  const cover = wallMarks(segment("none", "all"), 10, 10, "B");
  assert.equal(cover.length, 2, "cover one can walk through: both marks");
  assert.ok(cover.every((m) => m.shape.kind === "ring" && m.shape.x === 10 && m.shape.y === 10));
});
