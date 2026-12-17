import assert from "node:assert/strict";
import { test } from "node:test";
import { operative, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("def.untargetable resolver: disjoints homing shots and evades areas while existing DoT still ticks", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const phase = active("phase", [{ block: "def.untargetable", seconds: 2 }]);
  const burn = active("burn", [{ block: "del.target_enemy", range: 12, effects: [{ block: "dmg.dot", amount: 40, seconds: 3, interval: 0.5, type: "override" }] }]);
  const missile = active("missile", [{ block: "del.target_enemy", range: 12, speed: 10, effects: [{ block: "dmg.direct", amount: 180, type: "override" }] }]);
  const blast = active("blast", [{ block: "del.circle", range: 12, radius: 4, effects: [{ block: "dmg.direct", amount: 150, type: "override" }] }]);
  equip(s, A, [phase]);
  equip(s, B, [burn, missile, blast]);
  place(s, a, 38, 20);
  place(s, b, 46, 20);

  // Apply DoT and launch a slow homing missile, then go untargetable mid-flight.
  cast(s, B, "burn", { target: a });
  cast(s, B, "missile", { target: a });
  run(s, 2);
  assert.equal(s.world.entities.filter((e) => e.kind === "projectile" && e.subtype === "homing" && !e.removed).length, 1, "homing missile in flight");
  cast(s, A, "phase");
  const hpAfterPhase = a.hp;
  // Area blast cannot hit while untargetable, and the homing missile disjoints cleanly.
  cast(s, B, "blast", { x: 38, y: 20 });
  run(s, 25);
  assert.equal(s.world.entities.filter((e) => e.kind === "projectile" && e.subtype === "homing" && !e.removed).length, 0, "homing missile disjointed");
  // Only DoT ticked (~20–40 dmg), neither the 180 homing missile nor the 150 blast!
  assert.ok(hpAfterPhase - a.hp > 10 && hpAfterPhase - a.hp < 60, `existing DoT ticked (${(hpAfterPhase - a.hp).toFixed(1)}) while 180 homing + 150 blast missed`);
});

test("def.untargetable price: grows with duration and armour", () => {
  const s1 = active("u1", [{ block: "def.untargetable", seconds: 1 }]);
  const s2 = active("u2", [{ block: "def.untargetable", seconds: 3 }]);
  assert.ok(total([s2]) > total([s1]), "longer untargetability costs more");
  const baseDelta = total([s1]) - total([]);
  const armouredDelta = total([s1], { plating: 5, firewall: 5 }) - total([], { plating: 5, firewall: 5 });
  assert.ok(armouredDelta > baseDelta, `higher armour raises def.untargetable marginal price (${armouredDelta} > ${baseDelta})`);
});
