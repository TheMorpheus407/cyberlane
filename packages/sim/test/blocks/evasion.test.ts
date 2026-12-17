import assert from "node:assert/strict";
import { test } from "node:test";
import { hit, operative, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("def.evasion resolver: evades basic attacks up to hit limit while Programs still land", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const dodge = active("blur", [{ block: "def.evasion", seconds: 4, hits: 2 }]);
  equip(s, A, [dodge]);
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  cast(s, A, "blur");
  const hp0 = a.hp;
  // Two basic attacks miss completely.
  hit(s, a, 80, b, "kinetic", "basicAttack");
  hit(s, a, 80, b, "kinetic", "basicAttack");
  assert.equal(a.hp, hp0, "first two basic attacks evaded");
  // Programs bypass evasion even before hits are spent — and third attack lands after 2 charges spent.
  hit(s, a, 60, b, "override", "program");
  assert.equal(a.hp, hp0 - 60, "Program damage bypasses basic-attack evasion");
  const hpAfterProg = a.hp;
  hit(s, a, 60, b, "override", "basicAttack");
  assert.equal(a.hp, hpAfterProg - 60, "third basic attack lands once 2-hit evasion is spent");
  run(s, 1);
});

test("def.evasion price: grows with duration and hit cap", () => {
  const oneHit = active("e1", [{ block: "def.evasion", seconds: 4, hits: 1 }]);
  const threeHits = active("e2", [{ block: "def.evasion", seconds: 4, hits: 3 }]);
  const unlimited = active("e3", [{ block: "def.evasion", seconds: 4, hits: 0 }]);
  assert.ok(total([threeHits]) > total([oneHit]), "3-hit block costs more than 1-hit");
  assert.ok(total([unlimited]) > total([threeHits]), "full-duration evasion costs more than 3-hit cap");
});
