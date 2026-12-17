import assert from "node:assert/strict";
import { test } from "node:test";
import { seenByTeam } from "../../src/index.ts";
import { operative, place, run } from "../helpers.ts";
import { A, B, duel, equip, total } from "../programs.ts";

test("wld.sensor resolver: spawns orbiting vision Sensors that detect hidden enemies and can be destroyed", () => {
  const s = duel(18);
  const sensorProg = {
    id: "orbit",
    name: "Orbiters",
    root: {
      block: "act.passive",
      standing: [{ block: "wld.sensor", count: 2, vision: 12, distance: 4, integrity: 100, speed: 12, orbitSeconds: 6 }],
    },
  };
  equip(s, A, [sensorProg]);
  run(s, 3);
  const sensors = s.world.entities.filter((e) => e.kind === "sensor" && e.team === 0 && !e.removed);
  assert.equal(sensors.length, 2, "two orbiting sensors spawned");
  assert.equal(sensors[0].vision, 12);
  assert.equal(sensors[0].detects, true);

  // Place B inside the cover patch (40, 24) and A nearby so a sensor sees into cover.
  place(s, operative(s, A), 36, 24);
  place(s, operative(s, B), 40, 24);
  run(s, 3);
  assert.equal(seenByTeam(operative(s, B), 0), true, "sensor sees enemy inside cover");

  // Unequipping removes the sensors immediately.
  equip(s, A, []);
  run(s, 1);
  assert.equal(s.world.entities.filter((e) => e.kind === "sensor" && !e.removed).length, 0);
});

test("wld.sensor price: grows with count, vision radius, orbit distance and Sensor Integrity", () => {
  const mk = (p: Record<string, number>) => ({
    id: "s",
    root: { block: "act.passive", standing: [{ block: "wld.sensor", count: 1, vision: 8, distance: 3, integrity: 100, speed: 10, orbitSeconds: 6, ...p }] },
  });
  const base = total([mk({})]);
  assert.ok(base > 100, `base sensor costs > 100 CR (got ${base})`);
  assert.ok(total([mk({ count: 3 })]) > base, "more sensors cost more");
  assert.ok(total([mk({ vision: 16 })]) > base, "wider vision costs more");
  assert.ok(total([mk({ distance: 8 })]) > base, "wider orbit costs more");
  assert.ok(total([mk({ integrity: 300 })]) > base, "tougher sensors cost more");
});
