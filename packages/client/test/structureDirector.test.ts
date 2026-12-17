// Game state to structure state and clips (src/game/structureDirector.ts), against the state table of
// art/models/structures_table.json: Integrity as level, damaged below the threshold, destroyed, the Gate's fall,
// recharge and return, the Core protected and vulnerable, attack clips with their shot on the event.
import assert from "node:assert/strict";
import { test } from "node:test";
import table from "../../../art/models/structures_table.json" with { type: "json" };
import type { StructureInput, StructureKind, StructurePose, StructureSpec } from "../src/game/structureDirector.ts";
import { CORE_DIM, damagedThreshold, StructureDirector } from "../src/game/structureDirector.ts";

type Entry = { clips: StructureSpec["clips"]; states: Record<string, { enter?: string }> };
const T = table as unknown as Record<string, Entry>;

function spec(kind: StructureKind): StructureSpec {
  return { kind, clips: T[kind].clips, damagedBelow: damagedThreshold(T[kind].states.damaged?.enter) };
}

const base: StructureInput = { now: 0, status: "up", vulnerable: false, integrity: 1, recharge: null, returnLevel: 0.5, hasTarget: false };
const clips = (p: StructurePose): string[] => p.layers.map((l) => l.clip);
const time = (p: StructurePose, clip: string): number => p.layers.find((l) => l.clip === clip)?.time ?? -1;

test("the damaged threshold comes from the table (50 %)", () => {
  assert.equal(damagedThreshold(T.node.states.damaged.enter), 0.5);
  assert.equal(damagedThreshold(undefined), 0.5);
});

test("Node: Integrity is the level; below 50 % the plates come off once and hold; destroyed plays alone and the lights fade", () => {
  const d = new StructureDirector(spec("node"));
  let p = d.update({ ...base, now: 1, integrity: 0.8 });
  assert.deepEqual(clips(p), ["idle"]);
  assert.equal(p.level, 0.8);
  assert.equal(p.state, "intact");
  p = d.update({ ...base, now: 2, integrity: 0.49 });
  assert.deepEqual(clips(p), ["idle", "damaged"]);
  assert.equal(time(p, "damaged"), 0, "the damaged clip starts when the threshold is crossed");
  assert.equal(p.layers.find(l => l.clip === "damaged")?.weight, 0);
  const half = d.update({ ...base, now: 2.11, integrity: 0.48 }).layers.find(l => l.clip === "damaged");
  assert.ok(Math.abs((half?.weight ?? 0) - 0.5) < 1e-6);
  p = d.update({ ...base, now: 5, integrity: 0.4 });
  assert.ok(Math.abs(time(p, "damaged") - (T.node.clips.damaged.duration - 1e-4)) < 1e-6, "held at its end");
  assert.equal(p.state, "damaged");
  p = d.update({ ...base, now: 6, status: "destroyed", integrity: 0 });
  assert.deepEqual(clips(p), ["destroyed"]);
  assert.equal(p.level, 0);
  assert.equal(p.ledPower, 1, "lights still on at the start of the fall");
  p = d.update({ ...base, now: 6 + T.node.clips.destroyed.duration * 0.5, status: "destroyed", integrity: 0 });
  assert.equal(p.ledPower, 0, "lights off by 45 % of the clip");
});

test("a structure first seen in a state shows that state's end pose at once (no replay of the fall)", () => {
  const d = new StructureDirector(spec("node"));
  const p = d.update({ ...base, now: 50, status: "destroyed", integrity: 0 });
  assert.equal(p.ledPower, 0);
  assert.ok(time(p, "destroyed") > T.node.clips.destroyed.duration - 0.01);
  const g = new StructureDirector(spec("gate"));
  const q = g.update({ ...base, now: 50, status: "down", integrity: 0, recharge: 0.4 });
  assert.equal(q.state, "recharging");
});

test("Gate: down, the dial fills with the recharge times the return Integrity and pulses; back online plays reboot, then idle", () => {
  const d = new StructureDirector(spec("gate"));
  d.update({ ...base, now: 1, integrity: 0.3 });
  let p = d.update({ ...base, now: 2, status: "down", integrity: 0, recharge: 0 });
  assert.deepEqual(clips(p), ["shutdown", "damaged"]);
  assert.equal(time(p, "shutdown"), 0);
  assert.equal(p.state, "down");
  assert.equal(p.ledPower, 1);
  p = d.update({ ...base, now: 2 + T.gate.clips.shutdown.duration + 0.01, status: "down", integrity: 0, recharge: 0.05 });
  assert.equal(p.ledPower, 0, "team lights off after the shutdown");
  assert.equal(p.state, "recharging");
  p = d.update({ ...base, now: 60, status: "down", integrity: 0, recharge: 0.5 });
  assert.equal(p.level, 0.25, "half the recharge of a 50 % return");
  assert.ok(p.seqPower >= 0.1 && p.seqPower <= 1, "the dial pulses between 0.1 and 1");
  p = d.update({ ...base, now: 100, status: "up", integrity: 0.5 });
  assert.deepEqual(clips(p), ["reboot"], "reboot alone, plates back (no damaged clip)");
  assert.equal(p.state, "back online");
  assert.equal(p.ledPower, 0);
  p = d.update({ ...base, now: 100 + T.gate.clips.reboot.duration + 0.01, status: "up", integrity: 0.5 });
  assert.deepEqual(clips(p), ["idle"]);
  assert.equal(p.ledPower, 1);
  assert.equal(p.level, 0.5);
});

test("Core: protected with the data core at 12 %, vulnerable opens once and comes up to full power, protected again closes", () => {
  const d = new StructureDirector(spec("core"));
  let p = d.update({ ...base, now: 1 });
  assert.equal(p.state, "protected");
  assert.equal(p.corePower, CORE_DIM);
  assert.deepEqual(clips(p), ["idle"]);
  p = d.update({ ...base, now: 2, vulnerable: true });
  assert.deepEqual(clips(p), ["idle", "open"]);
  assert.equal(time(p, "open"), 0);
  assert.equal(p.corePower, CORE_DIM);
  p = d.update({ ...base, now: 2 + T.core.clips.open.duration, vulnerable: true });
  assert.equal(p.corePower, 1);
  assert.equal(p.state, "vulnerable");
  p = d.update({ ...base, now: 10, vulnerable: true, integrity: 0.3 });
  assert.equal(p.state, "vulnerable, damaged");
  assert.ok(clips(p).includes("damaged"));
  p = d.update({ ...base, now: 20, vulnerable: false, integrity: 0.3 });
  assert.ok(clips(p).includes("close"));
  p = d.update({ ...base, now: 20 + T.core.clips.close.duration, vulnerable: false, integrity: 0.3 });
  assert.equal(p.corePower, CORE_DIM);
  assert.equal(p.state, "protected, damaged");
});

test("attack: the shot leaves at the clip's hit; with a target the next clip starts early enough for its hit to meet the next shot", () => {
  const d = new StructureDirector(spec("gate"));
  const hit = T.gate.clips.attack.hit ?? 0;
  const period = 1 / 0.9;
  d.update({ ...base, now: 9, hasTarget: true });
  d.attack(10, period);
  let p = d.update({ ...base, now: 10, hasTarget: true });
  assert.ok(Math.abs(time(p, "attack") - hit) < 1e-9, "at the event the clip stands at its hit");
  // Before the next shot: the anticipated clip runs and its hit falls on the expected event.
  const next = 10 + period;
  p = d.update({ ...base, now: next - hit + 0.05, hasTarget: true });
  assert.ok(Math.abs(time(p, "attack") - 0.05) < 1e-6, "anticipated wind-up");
  d.attack(next, period);
  p = d.update({ ...base, now: next, hasTarget: true });
  assert.ok(Math.abs(time(p, "attack") - hit) < 1e-6, "the anticipated clip is kept, its hit on the shot");
  // Without a target nothing is anticipated.
  const e = new StructureDirector(spec("node"));
  e.attack(10, period);
  p = e.update({ ...base, now: 10 + T.node.clips.attack.duration + 0.01 });
  p = e.update({ ...base, now: 10 + period - (T.node.clips.attack.hit ?? 0) + 0.3 });
  assert.deepEqual(clips(p), ["idle"]);
});
