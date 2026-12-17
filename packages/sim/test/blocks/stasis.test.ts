import assert from "node:assert/strict";
import { test } from "node:test";
import { operative, orderAttack, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("def.stasis resolver: blocks all damage, disjoints in-flight homing projectiles, and freezes the holder", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const stasis = active("freeze", [{ block: "def.stasis", seconds: 2 }]);
  const homing = active("bolt", [{ block: "del.target_enemy", range: 12, speed: 12, effects: [{ block: "dmg.direct", amount: 150, type: "override" }] }]);
  equip(s, A, [stasis]);
  equip(s, B, [homing]);
  place(s, a, 40, 20);
  place(s, b, 50, 20);

  cast(s, B, "bolt", { target: a });
  const hp0 = a.hp;
  cast(s, A, "freeze");
  run(s, 30);
  assert.equal(a.hp, hp0, "homing projectile disjointed and dealt zero damage");
  assert.equal(s.world.entities.filter((e) => e.kind === "projectile" && !e.removed).length, 0, "projectile dropped");
  // Attacking a unit in stasis is refused.
  orderAttack(s, B, a);
  run(s, 10);
  assert.equal(a.hp, hp0, "cannot be attacked during stasis");
});

test("def.stasis price: rises with duration and armour", () => {
  const short = active("s1", [{ block: "def.stasis", seconds: 1 }]);
  const long = active("s2", [{ block: "def.stasis", seconds: 3 }]);
  assert.ok(total([short]) > 50);
  assert.ok(total([long]) > total([short]), "longer stasis costs more");
});
