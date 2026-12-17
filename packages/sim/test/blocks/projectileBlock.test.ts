import assert from "node:assert/strict";
import { test } from "node:test";
import { operative, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("def.projectile_block resolver: destroys enemy shots entering the barrier while instant areas bypass it", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const wall = active("ward", [{ block: "def.projectile_block", range: 4, radius: 2, seconds: 4, integrity: 0, follow: false }]);
  const shot = active("shot", [{ block: "del.line", range: 16, width: 0.6, speed: 20, onHit: [{ block: "dmg.direct", amount: 120, type: "override" }] }]);
  const circle = active("blast", [{ block: "del.circle", range: 16, radius: 2.5, effects: [{ block: "dmg.direct", amount: 70, type: "override" }] }]);
  equip(s, A, [wall]);
  equip(s, B, [shot, circle]);
  place(s, a, 38, 20);
  place(s, b, 48, 20);

  // Deploy barrier between A (38) and B (48) at x = 42.
  cast(s, A, "ward", { x: 42, y: 20 });
  const hp0 = a.hp;
  // Enemy line shot fires across x = 42 -> intercepted!
  cast(s, B, "shot", { x: 38, y: 20 });
  run(s, 20);
  assert.ok(hp0 - a.hp < 1, `enemy projectile blocked by barrier, damage taken: ${(hp0 - a.hp).toFixed(1)}`);

  // Counterplay: instant ground circle bypasses projectile barrier.
  const hp1 = a.hp;
  cast(s, B, "blast", { x: 38, y: 20 });
  run(s, 3);
  assert.ok(hp1 - a.hp > 65, "instant area bypasses projectile barrier");
});

test("def.projectile_block price: grows with duration, radius, follow, and indestructible integrity", () => {
  const base = active("w1", [{ block: "def.projectile_block", range: 3, radius: 2, seconds: 2, integrity: 0, follow: false }]);
  const bigger = active("w2", [{ block: "def.projectile_block", range: 3, radius: 4, seconds: 2, integrity: 0, follow: false }]);
  const destructible = active("w3", [{ block: "def.projectile_block", range: 3, radius: 2, seconds: 2, integrity: 300, follow: false }]);
  const mobile = active("w4", [{ block: "def.projectile_block", range: 3, radius: 2, seconds: 2, integrity: 0, follow: true }]);
  assert.ok(total([bigger]) > total([base]), "wider barrier costs more");
  assert.ok(total([base]) > total([destructible]), "indestructible barrier costs more than destructible");
  assert.ok(total([mobile]) > total([base]), "following barrier costs more");
});
