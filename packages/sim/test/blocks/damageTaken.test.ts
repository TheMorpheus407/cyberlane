// Tests for trg.on_damage_taken: reactive retaliation on the attacker, anti-loop reflect source, and pricing.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { ProgramDef } from "../../src/index.ts";
import { operative, orderAttack, run } from "../helpers.ts";
import { A, B, duel, equip, total } from "../programs.ts";

const thorns = (flat = 20, plating = 0.25, sources: string[] = ["basicAttack"]): ProgramDef => ({
  id: "thorns",
  root: {
    block: "act.passive",
    trigger: {
      block: "trg.on_damage_taken",
      sources,
      affects: ["operative", "drone", "neutral"],
      effects: [{ block: "dmg.direct", type: "override", amount: { flat, plating } }],
    },
  },
});

test("trg.on_damage_taken resolver: hits the attacker back with reflect damage and never loops between two thorns", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  // Both Operatives wear Thorns: B's hit triggers A's Thorns, which deals sourceKind "reflect" and must NOT re-trigger B's Thorns.
  equip(s, A, [thorns(20, 0.5, ["basicAttack", "program", "daemon"])]);
  equip(s, B, [thorns(20, 0.5, ["basicAttack", "program", "daemon"])]);
  a.baseRegen = 0;
  a.regen = 0;
  b.baseRegen = 0;
  b.regen = 0;
  const a0 = a.hp;
  const b0 = b.hp;
  orderAttack(s, B, a);
  run(s, 15);
  // A has 20 plating -> thorns deals 20 + 0.5*20 = 30 Override back to B.
  const bLost = b0 - b.hp;
  const aLost = a0 - a.hp;
  assert.ok(Math.abs(bLost - 30) < 1e-4, `attacker took exactly one thorns hit of 30, got ${bLost}`);
  // A took only B's single basic attack (50 * 100/120 = 41.667), no second reflect bounce from B's Thorns.
  assert.ok(Math.abs(aLost - (50 * 100) / 120) < 1e-3, `defender took only basic attack (${aLost}), no reflect loop`);
});

test("trg.on_damage_taken price: grows with reflected damage, sources and Plating scaling", () => {
  const low = total([thorns(10, 0, ["basicAttack"])]);
  const high = total([thorns(30, 0, ["basicAttack"])]);
  const moreSources = total([thorns(10, 0, ["basicAttack", "program", "drone"])]);
  assert.ok(low > 25 && high > low * 2, `more damage costs more: ${low} vs ${high}`);
  assert.ok(moreSources > low * 1.5, `more incoming sources costs more: ${moreSources} vs ${low}`);
  const scaled = thorns(10, 0.4, ["basicAttack"]);
  const cross = total([scaled], { plating: 6 }) - total([], { plating: 6 }) - total([scaled]);
  assert.ok(cross > 40, `Plating scaling creates a positive cross term: ${cross}`);
});
