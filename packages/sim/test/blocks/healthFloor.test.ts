import assert from "node:assert/strict";
import { test } from "node:test";
import { hit, operative, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("def.health_floor resolver: refuses lethal damage and executes down to the floor while active", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const stand = active("stand", [{ block: "def.health_floor", minPct: 0.1, seconds: 3 }]);
  const exec = active("exec", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.execute", threshold: 0.3 }] }]);
  equip(s, A, [stand]);
  equip(s, B, [exec]);
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  cast(s, A, "stand");
  // Massive lethal hit cannot kill; clamps at 10% of 600 = 60 Integrity.
  hit(s, a, 5000, b, "override");
  run(s, 1);
  assert.equal(a.alive, true, "survived lethal burst");
  assert.ok(a.hp >= 60, `clamped at >= 60 HP, got ${a.hp}`);

  // Even dmg.execute cannot kill through health_floor!
  cast(s, B, "exec", { target: a });
  run(s, 3);
  assert.equal(a.alive, true, "survived execute under health floor");
  assert.ok(a.hp >= 60, `still at >= 60 HP after execute, got ${a.hp}`);
});

test("def.health_floor price: grows with duration, floor share, and offence", () => {
  const short = active("hf1", [{ block: "def.health_floor", minPct: 0.05, seconds: 2 }]);
  const long = active("hf2", [{ block: "def.health_floor", minPct: 0.05, seconds: 5 }]);
  const higher = active("hf3", [{ block: "def.health_floor", minPct: 0.25, seconds: 2 }]);
  assert.ok(total([long]) > total([short]), "longer floor costs more");
  assert.ok(total([higher]) > total([short]), "higher Integrity floor costs more");
});
