import assert from "node:assert/strict";
import { test } from "node:test";
import { CC_STUN } from "../../src/index.ts";
import { operative, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("def.invulnerable resolver: blocks all damage including executes while still allowing CC", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const inv = active("inv", [{ block: "def.invulnerable", seconds: 2 }]);
  const hit = active("hit", [
    { block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 250, type: "override" }, { block: "cc.stun", seconds: 1 }] },
  ]);
  equip(s, A, [inv]);
  equip(s, B, [hit]);
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  cast(s, A, "inv");
  const hp0 = a.hp;
  cast(s, B, "hit", { target: a });
  run(s, 5);
  assert.equal(a.hp, hp0, "invulnerable unit takes zero Override damage");
  assert.ok((a.cc & CC_STUN) !== 0, "counterplay: CC still applies during invulnerability");
});

test("def.invulnerable price: dearer than stasis and scales with duration and offence", () => {
  const inv = active("i1", [{ block: "def.invulnerable", seconds: 2 }]);
  const invLong = active("i2", [{ block: "def.invulnerable", seconds: 4 }]);
  const st = active("s1", [{ block: "def.stasis", seconds: 2 }]);
  assert.ok(total([inv]) > total([st]), "unrestricted invulnerability costs more than stasis");
  assert.ok(total([invLong]) > total([inv]), "longer invulnerability costs more");
  const carry = total([inv], { weapon: 10 }) - total([], { weapon: 10 });
  assert.ok(carry > total([inv]) - total([]), "scales with carry weapon output");
});
