// Tests for def.lifesteal: healing from dealt damage by source kind, non-structure exclusion, reservation and pricing.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { ProgramDef } from "../../src/index.ts";
import { quoteBuild, retainedPrograms } from "../../src/index.ts";
import { operative, orderAttack, place, run, structure } from "../helpers.ts";
import { A, B, active, cast, duel, equip, targeted, total } from "../programs.ts";

const passiveDrain = (pct = 0.2, sources: string[] = ["basicAttack"]): ProgramDef => ({
  id: "drain",
  root: { block: "act.passive", standing: [{ block: "def.lifesteal", pct, sources }] },
});

const timedDrain = (pct = 0.25, seconds = 5): ProgramDef =>
  active("surge", [{ block: "def.lifesteal", pct, sources: ["basicAttack", "program"], seconds }]);

test("def.lifesteal resolver: heals for share of dealt damage by source, skips structures, and reserves while timed", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [passiveDrain(0.2, ["basicAttack"])]);
  run(s, 2);
  a.hp = 300;
  a.baseRegen = 0;
  a.regen = 0;
  b.baseRegen = 0;
  b.regen = 0;
  const bBefore = b.hp;
  orderAttack(s, A, b);
  run(s, 12);
  const dealt = bBefore - b.hp;
  assert.ok(dealt > 30, `dealt ${dealt}`);
  assert.ok(Math.abs(a.hp - 300 - dealt * 0.2) < 1e-4, `healed 20% of dealt (${dealt * 0.2}), hp delta ${a.hp - 300}`);

  // Structures do not trigger lifesteal.
  const tower = structure(s, "B.mid.outer");
  place(s, a, tower.x - 5, tower.y);
  a.hp = 300;
  orderAttack(s, A, tower);
  run(s, 15);
  assert.equal(a.hp, 300, "no healing from attacking a structure");

  // Program lifesteal heals on Program hits and a timed buff reserves its Program until expiry.
  const s2 = duel(5);
  const a2 = operative(s2, A);
  const b2 = operative(s2, B);
  const zap = targeted("zap", [{ block: "dmg.direct", type: "override", amount: 100 }]);
  equip(s2, A, [timedDrain(0.3, 4), zap]);
  a2.hp = 200;
  a2.baseRegen = 0;
  a2.regen = 0;
  assert.equal(cast(s2, A, "surge", {}).reason, null);
  run(s2, 1);
  assert.equal(cast(s2, A, "zap", { target: b2 }).reason, null);
  run(s2, 2);
  assert.ok(Math.abs(a2.hp - 230) < 1e-4, `healed 30% of 100 Program damage: hp ${a2.hp}`);
  place(s2, a2, 6, 18);
  assert.deepEqual(retainedPrograms(s2.world, A, []).map((p) => p.id), ["surge"], "timed lifesteal reserves its Program");
  const sellAll = quoteBuild(s2.ctx, s2.world, A, { augments: {}, programs: [] });
  assert.equal(sellAll.price, total([timedDrain(0.3, 4)]), "reserved lifesteal keeps its price in E");
  assert.equal(sellAll.refund, total([timedDrain(0.3, 4), zap]) - total([timedDrain(0.3, 4)]), "refunds zap and its synergy, never the reserved lifesteal");
});

test("def.lifesteal price: scales with pct, Weapon Power, Fire Rate, defences and Program damage synergy", () => {
  const low = total([passiveDrain(0.1)]);
  const high = total([passiveDrain(0.25)]);
  assert.ok(low > 25 && high > low * 2, `10% (${low}) < 25% (${high})`);
  // Synergy with Weapon Power, Fire Rate, and Plating.
  const withWeapon = total([passiveDrain(0.15)], { weapon: 6 }) - total([], { weapon: 6 });
  const alone = total([passiveDrain(0.15)]);
  assert.ok(withWeapon > alone + 50, `weapon synergy: ${withWeapon} > ${alone}`);
  const withPlating = total([passiveDrain(0.15)], { plating: 6 }) - total([], { plating: 6 });
  assert.ok(withPlating > alone + 20, `armour synergy: ${withPlating} > ${alone}`);
  // Program lifesteal alone sits at the floor and grows when paired with a damage Program (order-independent).
  const spellDrain = passiveDrain(0.2, ["program"]);
  const nuke = targeted("nuke", [{ block: "dmg.direct", amount: 180 }]);
  assert.equal(total([spellDrain]), 25, "spell lifesteal with no damage Programs sits at floor");
  const together = total([spellDrain, nuke]);
  assert.ok(together > total([nuke]) + 40, `spell lifesteal prices Program damage: ${together} vs ${total([nuke])}`);
  assert.equal(together, total([nuke, spellDrain]), "order independent");
});
