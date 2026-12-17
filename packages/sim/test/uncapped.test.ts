// Levels without a cap: bought stats and bought amounts go on for good at a price that keeps
// rising; where the simulation or a rule sets a limit the value saturates smoothly instead of the purchase being
// refused; and nothing below the old caps changes.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { BuildRequest } from "../src/index.ts";
import { DEFAULT_CATALOGUE, buildPrice, commitBuild, compileProgram, BLOCKS, findStep, hashWorld, standingStats } from "../src/index.ts";
import { MAX_AUGMENT_LEVEL, augmentBonus, saturate } from "../src/content/statLimits.ts";
import { amountScaledCap } from "../src/programs/scaling.ts";
import { loadBalance, operative, orderAttack, place, run, scene } from "./helpers.ts";
import { A, B, active, equip } from "./programs.ts";

const EMPTY: BuildRequest = { augments: {}, programs: [] };

test("uncapped: up to its reference level every stat is worth exactly what it was (full steps)", () => {
  const s = scene();
  const balance = loadBalance();
  for (const id of Object.keys(balance.augments)) {
    const a = balance.augments[id];
    for (const level of [1, Math.ceil(a.maxLevel / 2), a.maxLevel]) {
      assert.equal(augmentBonus(s.ctx.rules, a, level), level * a.perLevel, `${id} at level ${level}`);
    }
  }
});

test("uncapped: the saturation curve is smooth at the knee, rising, and never reaches its limit", () => {
  assert.equal(saturate(3, 5, 10), 3);
  assert.equal(saturate(5, 5, 10), 5);
  assert.ok(Math.abs(saturate(5.001, 5, 10) - 5.001) < 1e-5, "slope 1 just beyond the knee");
  let prev = 5;
  for (const x of [6, 8, 12, 50, 1000, 1e9]) {
    const v = saturate(x, 5, 10);
    assert.ok(v > prev && v < 10, `saturate(${x}) = ${v}`);
    prev = v;
  }
  assert.equal(saturate(7, 5, 5), 5, "a knee on the limit is a plain limit");
});

test("uncapped: fire rate can be bought far past its old cap; every level costs Credits and the price keeps rising", () => {
  const s = scene();
  let build = EMPTY;
  let price = 0;
  let lastCost = 0;
  for (let level = 1; level <= 120; level++) {
    const step = findStep(s.ctx.pricing, build, "stat:fireRate:up", DEFAULT_CATALOGUE);
    assert.ok(step, `level ${level} is offered`);
    assert.ok(step.cost >= 1, `level ${level} costs Credits (${step.cost})`);
    assert.ok(step.price > price, `the build price rises at level ${level}`);
    price = step.price;
    lastCost = step.cost;
    build = step.build;
  }
  assert.equal(build.augments.fireRate, 120);
  assert.ok(lastCost >= 1);
  const old = s.ctx.rules.augments.fireRate.maxLevel;
  assert.ok(standingStats(s.ctx.rules, { fireRate: old + 10 }).fireRate > standingStats(s.ctx.rules, { fireRate: old }).fireRate + 0.99, "ten levels past the old cap are ten full steps");
});

test("uncapped: at the highest level the attack interval stays above one tick and the fight runs", () => {
  const s = scene();
  const all: Record<string, number> = {};
  for (const id of s.ctx.rules.augmentIds) all[id] = MAX_AUGMENT_LEVEL;
  equip(s, A, [], all, true, 1e15);
  const a = operative(s, A);
  const b = operative(s, B);
  assert.ok(a.atkCooldown >= 2, `attack interval ${a.atkCooldown} ticks`);
  assert.ok(a.baseSpeed * s.ctx.rules.tickRate < s.ctx.rules.tickRate / 2, "move speed stays below half a metre a tick");
  assert.ok(Math.abs(a.radius - 1.25) < 1e-6, "the body stays at the widest the map lets through");
  assert.ok(a.critChance <= 1 && a.baseLifesteal <= 0.8 && a.kineticPen <= 0.6 && a.resilience <= 80);
  assert.ok(a.vision <= s.ctx.visionReach, "vision stays inside the reach every sight check searches");
  for (const v of [a.maxHp, a.baseAtkDamage, a.atkRange, a.projSpeed, a.basePlating, a.baseCompute, a.bwMax, a.enMax]) assert.ok(Number.isFinite(v) && v > 0);
  const price = buildPrice(s.ctx, { augments: all });
  assert.ok(Number.isSafeInteger(price) && price > 0, `the price stays a whole number (${price})`);
  place(s, a, 40, 20);
  place(s, b, 45, 20);
  b.maxHp = b.hp = 1e9;
  orderAttack(s, A, b);
  run(s, 90);
  assert.ok(b.hp < 1e9 && Number.isFinite(b.hp), "attacks land");
  assert.ok(Number.isFinite(a.hp) && a.hp > 0);
  assert.equal(hashWorld(s.world), hashWorld(s.world), "the state still hashes");
  const over = commitBuild(s.ctx, s.world, A, { augments: { weapon: MAX_AUGMENT_LEVEL + 1 }, programs: [] });
  assert.equal(over.reason, "aboveMaxLevel", "beyond the engineering limit of the wire a level is refused");
});

test("uncapped: limited stats saturate towards their limit and keep rising level by level", () => {
  const s = scene();
  const rate = (level: number): number => standingStats(s.ctx.rules, { fireRate: level }).fireRate;
  const limit = s.ctx.rules.tickRate / 2;
  let prev = rate(0);
  for (const level of [20, 70, 100, 200, 500, MAX_AUGMENT_LEVEL]) {
    const v = rate(level);
    assert.ok(v > prev && v < limit, `fire rate at level ${level}: ${v}`);
    prev = v;
  }
  const res = (level: number): number => standingStats(s.ctx.rules, { resilience: level }).resilience;
  assert.equal(res(10), 50);
  assert.ok(res(11) > 50 && res(11) < 55 + 1e-9 && res(400) < 80, "resilience goes on past 50 % and stays below 80 %");
  // A stat that sits on its limit at the reference level offers no step: nothing would change.
  assert.equal(findStep(s.ctx.pricing, { augments: { critChance: 20 }, programs: [] }, "stat:critChance:up", DEFAULT_CATALOGUE), null);
  assert.ok(findStep(s.ctx.pricing, { augments: { critChance: 21 }, programs: [] }, "stat:critChance:down", DEFAULT_CATALOGUE));
});

test("uncapped: an amount and its scaling can be bought past the old maximum; scaling stays tied to the base", () => {
  const s = scene();
  const big = active("big", [{ block: "del.target_enemy", range: 8, effects: [{ block: "dmg.direct", amount: { flat: 20000, weaponPower: 12 }, type: "override" }] }]);
  const r = compileProgram(big, BLOCKS, s.ctx.rules.programs);
  assert.ok(r.program, r.errors.join(" | "));
  assert.ok(!compileProgram(active("huge", [{ block: "dmg.direct", amount: 2_000_000, type: "override" }]), BLOCKS, s.ctx.rules.programs).program, "the engineering limit still holds");
  assert.equal(amountScaledCap(100, 5000), 850);
  assert.equal(amountScaledCap(20000, 5000), 100350, "the scaled part grows with the base, without a ceiling of its own");
  // The catalogue keeps offering the base and the scaling of a starter far past the old maxima, at rising prices.
  let build = findStep(s.ctx.pricing, EMPTY, "add:needle", DEFAULT_CATALOGUE)?.build as BuildRequest;
  let price = buildPrice(s.ctx, build);
  for (let i = 0; i < 400; i++) {
    const step = findFlatUp(s, build);
    assert.ok(step, `step ${i} of the base amount is offered`);
    assert.ok(step.cost >= 1 && step.price > price);
    price = step.price;
    build = step.build;
  }
});

function findFlatUp(s: ReturnType<typeof scene>, build: BuildRequest) {
  const id = (build.programs ?? [])[0].id;
  const probe = [`prog:${id}:root.do[0].onHit[0]:amount.flat:up`, `prog:${id}:root.do[0].effects[0]:amount.flat:up`];
  for (const stepId of probe) {
    const step = findStep(s.ctx.pricing, build, stepId, DEFAULT_CATALOGUE);
    if (step) return step;
  }
  return null;
}
