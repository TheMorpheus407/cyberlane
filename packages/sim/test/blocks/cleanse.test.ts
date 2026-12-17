import assert from "node:assert/strict";
import { test } from "node:test";
import { CC_AIRBORNE, CC_STUN } from "../../src/index.ts";
import { operative, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("def.cleanse resolver: usable while stunned to strip stun/debuffs, grants CC immunity, and leaves airborne alone", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const purge = active("purge", [{ block: "def.cleanse", scope: "all", immuneSeconds: 1 }]);
  const stun = active("stun", [
    { block: "del.target_enemy", range: 10, effects: [{ block: "cc.stun", seconds: 3 }, { block: "st.vulnerable", pct: 0.3, seconds: 4 }] },
  ]);
  const knockup = active("pop", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.airborne", seconds: 2 }] }]);
  equip(s, A, [purge]);
  equip(s, B, [stun, knockup]);
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  cast(s, B, "stun", { target: a });
  assert.ok((a.cc & CC_STUN) !== 0, "stunned first");
  // Self-cleanse works while stunned and clears both stun and vulnerability!
  cast(s, A, "purge");
  assert.equal(a.cc, 0, "stun and vulnerability cleansed");

  // Brief post-cleanse CC immunity blocks an immediate follow-up knock-up.
  cast(s, B, "pop", { target: a });
  assert.equal(a.cc & CC_AIRBORNE, 0, "CC immunity prevents follow-up CC");

  // Once immunity ends and airborne lands, purge cannot be cast while airborne.
  run(s, 35);
  s.world.players[A].programs[0].charges = 1;
  s.world.players[B].programs[1].charges = 1;
  cast(s, B, "pop", { target: a });
  assert.ok((a.cc & CC_AIRBORNE) !== 0, "airborne landed");
  cast(s, A, "purge");
  assert.ok((a.cc & CC_AIRBORNE) !== 0, "cleanse cannot remove or cast during airborne");
});

test("def.cleanse price: scope all and CC immunity raise price", () => {
  const ccOnly = active("c1", [{ block: "def.cleanse", scope: "cc", immuneSeconds: 0 }]);
  const all = active("c2", [{ block: "def.cleanse", scope: "all", immuneSeconds: 0 }]);
  const immune = active("c3", [{ block: "def.cleanse", scope: "cc", immuneSeconds: 1.5 }]);
  assert.ok(total([all]) > total([ccOnly]), "cleansing debuffs costs more than CC only");
  assert.ok(total([immune]) > total([ccOnly]), "post-cleanse immunity costs more");
});
