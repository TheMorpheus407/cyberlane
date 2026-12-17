import assert from "node:assert/strict";
import test from "node:test";
import { loadContent } from "@cyberlane/league";
import type { TeamName } from "@cyberlane/sim";
import { laneGuidePlacement } from "../src/game/guide/laneGuidePlacement.ts";
import { LaneGuideModel } from "../src/game/guide/laneGuideModel.ts";
import { Nav } from "../src/game/nav.ts";

function setup(team: TeamName) {
  const { map, balance } = loadContent("backstreet", "1v1");
  const base = map.bases.find(b => b.team === team)!;
  const nav = new Nav(map, balance, team);
  return { guide: new LaneGuideModel(map, team, nav), nav, base };
}

test("the lane guide waits for a manual order and confirmed movement, then holds a stationary target", () => {
  const { guide, base } = setup("A");
  const self = { ...base.spawns[0], inBase: true, alive: true };
  guide.observe(self);
  assert.deepEqual(guide.marks, []);
  guide.ordered(self);
  guide.observe(self);
  assert.deepEqual(guide.marks, []);
  self.x += 0.1;
  guide.observe(self);
  assert.ok(guide.marks.length);
  const initial = guide.marks;
  self.x += 2.9;
  for (let i = 0; i < 600; i++) guide.observe(self);
  assert.equal(guide.marks, initial);
});

for (const team of ["A", "B"] as const) {
  test(`following ground marks reaches the actual lane from each Backstreet spawn on team ${team}`, () => {
    const { base } = setup(team);
    for (const spawn of base.spawns) {
      const { guide, nav } = setup(team);
      const self = { ...spawn, alive: true, inBase: true };
      guide.ordered(self);
      self.x += team === "A" ? 0.5 : -0.5;
      guide.observe(self);
      for (let i = 0; self.inBase && i < 12; i++) {
        const next = guide.marks[0];
        assert.ok(next);
        assert.ok(nav.isOpen(next.x, next.y));
        assert.ok(nav.path(self.x, self.y, next.x, next.y));
        assert.ok(Math.hypot(self.x - next.x, self.y - next.y) > 2);
        self.x = next.x;
        self.y = next.y;
        self.inBase = Math.hypot(self.x - base.x, self.y - base.y) <= base.r;
        guide.observe(self);
      }
      assert.equal(self.inBase, false);
      assert.deepEqual(guide.marks, []);
      Object.assign(self, spawn, { inBase: true });
      guide.ordered(self);
      self.x++;
      guide.observe(self);
      assert.deepEqual(guide.marks, []);
    }
  });
}

test("panning ahead offers visible route ground and keeps the marker clear of the player's bar", () => {
  const project = (x: number, height: number, y: number) => ({ x, y: y - height * 35, visible: true });
  const self = { x: 300, y: 370 };
  const marks = [
    { x: -40, y: 300, direction: { x: 1, y: 0 } },
    { x: 320, y: 280, direction: { x: 1, y: 0 } },
    { x: 570, y: 270, direction: { x: 1, y: 0 } },
  ];
  assert.deepEqual(laneGuidePlacement(marks, self, 1280, 720, project), { kind: "ground", x: 570, y: 270, angle: 0 });
  assert.equal(laneGuidePlacement(marks.slice(0, 2), self, 1280, 720, project).kind, "follow");
});
