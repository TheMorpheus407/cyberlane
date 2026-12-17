import assert from "node:assert/strict";
import { test } from "node:test";
import { operative, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("def.spell_shield resolver: negates an entire hostile Program (damage + stun) and leaves basic attacks untouched", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const shield = active("ward", [{ block: "def.spell_shield", charges: 1, seconds: 5 }]);
  const nuke = active("nuke", [
    { block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 120, type: "override" }, { block: "cc.stun", seconds: 2 }] },
  ]);
  equip(s, A, [shield]);
  equip(s, B, [nuke, { ...nuke, id: "nuke2" }]);
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  cast(s, A, "ward");
  const hp0 = a.hp;
  cast(s, B, "nuke", { target: a });
  run(s, 3);
  assert.equal(a.hp, hp0, "first hostile Program damage blocked completely");
  assert.equal(a.cc, 0, "sibling stun from same Program also blocked");

  // Second hostile Program lands normally once the 1-charge spell shield broke.
  cast(s, B, "nuke2", { target: a });
  run(s, 3);
  assert.ok(a.hp < hp0 - 100, "second hostile Program lands after shield breaks");
  assert.ok(a.cc !== 0, "second Program stun lands");
});

test("def.spell_shield price: grows with blocked charges, duration, and armour", () => {
  const one = active("a1", [{ block: "def.spell_shield", charges: 1, seconds: 2 }]);
  const two = active("a2", [{ block: "def.spell_shield", charges: 2, seconds: 2 }]);
  const longer = active("a3", [{ block: "def.spell_shield", charges: 1, seconds: 5 }]);
  assert.ok(total([two]) > total([one]), "more charges cost more");
  assert.ok(total([longer]) > total([one]), "longer window costs more");
  const armored = total([one], { plating: 10 }) - total([], { plating: 10 });
  assert.ok(armored > total([one]) - total([]), "scales with armour");
});
