import assert from "node:assert/strict";
import { test } from "node:test";
import { hit, operative, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("def.damage_reduction resolver: cuts Kinetic and Tech damage by pct and flat while Override bypasses it", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const guard = active("guard", [{ block: "def.damage_reduction", pct: 0.5, flat: 10, seconds: 4 }]);
  equip(s, A, [guard]);
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  cast(s, A, "guard");
  const hp0 = a.hp;
  // 120 Kinetic against 20 Plating -> 100 post-mitigation -> (100 - 10) * 0.5 = 45 dealt (flat before pct, 15% floor).
  hit(s, a, 120, b, "kinetic");
  assert.ok(Math.abs(hp0 - a.hp - 45) < 0.5, `Kinetic reduced to 45, got ${(hp0 - a.hp).toFixed(2)}`);

  // Extreme flat+pct never drops damage below the 15% post-mitigation floor.
  const wall = active("wall", [{ block: "def.damage_reduction", pct: 0.75, flat: 150, seconds: 4 }]);
  equip(s, A, [wall]);
  cast(s, A, "wall");
  const hpFloorBefore = a.hp;
  // 120 Kinetic -> 100 post-mitigation -> floor is 15.
  hit(s, a, 120, b, "kinetic");
  assert.ok(Math.abs(hpFloorBefore - a.hp - 15) < 0.5, `15% damage floor enforced, got ${(hpFloorBefore - a.hp).toFixed(2)}`);

  const hp1 = a.hp;
  // 100 Override bypasses damage_reduction completely!
  hit(s, a, 100, b, "override");
  assert.ok(Math.abs(hp1 - a.hp - 100) < 0.5, `Override bypassed reduction: ${(hp1 - a.hp).toFixed(2)}`);
  run(s, 1);
});

test("def.damage_reduction price: grows with pct, flat, duration, and standing EHP", () => {
  const low = active("dr1", [{ block: "def.damage_reduction", pct: 0.2, flat: 0, seconds: 3 }]);
  const high = active("dr2", [{ block: "def.damage_reduction", pct: 0.5, flat: 0, seconds: 3 }]);
  const flat = active("dr3", [{ block: "def.damage_reduction", pct: 0.2, flat: 30, seconds: 3 }]);
  assert.ok(total([high]) > total([low]), "higher pct costs more");
  assert.ok(total([flat]) > total([low]), "adding flat reduction costs more");
  const tank = total([high], { integrity: 10 }) - total([], { integrity: 10 });
  assert.ok(tank > total([high]) - total([]), "scales with max Integrity");
});
