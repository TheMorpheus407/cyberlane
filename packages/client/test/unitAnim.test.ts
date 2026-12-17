// Clip choice of Drone and neutral models (src/game/unitAnim.ts) with the clips of art/models/units_table.json:
// idle and move by drawn speed (move clip time-scaled to the unit's speed), attack with its hit on the event and the
// next one anticipated while standing, death once with the lights going off.
import assert from "node:assert/strict";
import { test } from "node:test";
import table from "../../../art/models/units_table.json" with { type: "json" };
import type { UnitClips } from "../src/game/unitAnim.ts";
import { UnitAnimator } from "../src/game/unitAnim.ts";

const T = table as unknown as Record<string, UnitClips>;

test("idle when standing, move when walking, the move clip running at the unit's speed over the authored speed", () => {
  const a = new UnitAnimator(T.drone_melee, 0);
  let p = a.update(0.016, 0);
  assert.equal(p.clip, "idle");
  p = a.update(0.032, 3.5);
  assert.equal(p.clip, "move");
  const t0 = p.time;
  p = a.update(0.132, 3.5);
  // 0.1 s at 3.5 m/s on a clip authored for 1.6 m/s: 0.219 s of clip.
  const expected = (t0 + 0.1 * (3.5 / 1.6)) % T.drone_melee.clips.move.duration;
  assert.ok(Math.abs(p.time - expected) < 1e-6, `${p.time} vs ${expected}`);
  // Very fast (a push) is capped at 2.6 times.
  const b = new UnitAnimator(T.drone_melee, 0);
  b.update(0, 20);
  p = b.update(0.05, 20);
  assert.ok(Math.abs(p.time - 0.05 * 2.6) < 1e-6);
});

test("blends: the new clip fades in over 0.12 s from the old one", () => {
  const a = new UnitAnimator(T.drone_ranged, 0);
  a.update(0, 0);
  let p = a.update(0.016, 3.5);
  assert.equal(p.from, "idle");
  assert.ok(p.mix < 0.2);
  p = a.update(0.2, 3.5);
  assert.equal(p.from, null);
  assert.equal(p.mix, 1);
});

test("attack: the clip stands at its hit when the shot leaves, and the next is anticipated while the unit stands", () => {
  for (const name of ["drone_melee", "drone_ranged", "drone_siege", "scrap_hound", "vending_mimic", "scrub_disc"]) {
    const spec = T[name];
    const hit = spec.clips.attack.hit ?? 0;
    const a = new UnitAnimator(spec, 0);
    a.update(9.9, 0);
    a.attack(10, 1);
    let p = a.update(10, 0);
    assert.equal(p.clip, "attack", name);
    assert.ok(Math.abs(p.time - hit) < 1e-9, `${name}: hit at the event`);
    p = a.update(11 - hit + 0.02, 0);
    assert.equal(p.clip, "attack", `${name}: the next attack's wind-up shows`);
    assert.ok(Math.abs(p.time - 0.02) < 1e-6);
    a.attack(11, 1);
    p = a.update(11, 0);
    assert.ok(Math.abs(p.time - hit) < 1e-6, `${name}: the anticipated clip meets the shot`);
  }
  // Walking off: no anticipation.
  const w = new UnitAnimator(T.drone_ranged, 0);
  w.attack(10, 1);
  w.update(10, 0);
  w.update(10.5, 3.5);
  const p = w.update(11 - (T.drone_ranged.clips.attack.hit ?? 0) + 0.05, 3.5);
  assert.equal(p.clip, "move");
});

test("death: once from its start, held at its end, lights off between 30 % and 80 %", () => {
  const a = new UnitAnimator(T.drone_siege, 0);
  a.update(1, 0);
  a.death(2);
  let p = a.update(2, 0);
  assert.equal(p.clip, "death");
  assert.equal(p.time, 0);
  assert.equal(p.ledPower, 1);
  const d = T.drone_siege.clips.death.duration;
  p = a.update(2 + d * 0.85, 0);
  assert.equal(p.ledPower, 0);
  p = a.update(2 + d + 3, 0);
  assert.ok(Math.abs(p.time - (d - 1e-4)) < 1e-9);
  a.attack(9, 1);
  assert.equal(a.update(9, 0).clip, "death", "a dead unit does not attack");
});

test("restarting an attack clip blends smoothly instead of snapping in one frame", () => {
  const spec = T.vending_mimic;
  const a = new UnitAnimator(spec, 0);
  a.update(1.0, 0);
  a.attack(1.0, 0.9);
  a.update(1.0, 0);
  a.update(1.5, 0);
  // Anticipating or re-triggering the next attack while still in attack smoothly blends from the previous pose.
  a.attack(1.55, 0.9);
  const p = a.update(1.56, 0);
  assert.equal(p.clip, "attack");
  assert.equal(p.from, "attack");
  assert.ok(p.mix < 0.5, `expected smooth blend, got mix=${p.mix}`);
});
