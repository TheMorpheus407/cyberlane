import assert from "node:assert/strict";
import { test } from "node:test";
import type { BuildRequest } from "@cyberlane/sim";
import { createPreview } from "@cyberlane/sim";
import { scene } from "../../sim/test/helpers.ts";
import { canAffordPurchase, characterModel, characterPlan } from "../src/shop/characterModel.ts";
import { matchesPurchase } from "../src/shop/purchase.ts";
import { PASSIVES, STARTERS } from "../src/shop/starters.ts";

const { ctx } = scene({ uplink: true });
const preview = createPreview(ctx.balance, ctx.pricingData, ctx.windowTicks, ctx.teamSize);
const draft = { augments: { weapon: 1 }, programs: [STARTERS[0]] };
const plan = characterPlan(ctx.balance, draft, preview, [null, STARTERS[0].id, null]);

test("starter and passive offers use whole-build deltas and all 23 stats expose up and down steps", () => {
  const credits = Math.max(...[...plan.starters, ...plan.passiveOffers, ...plan.slots[1].offers].map(o => o.price));
  const m = characterModel(plan, { credits, canShop: true }, false);
  assert.equal(m.innate?.id, "uplink");
  assert.equal(m.stats.length, 23);
  assert.deepEqual(m.slots.map(slot => slot.spell?.id ?? null), [null, STARTERS[0].id, null]);
  assert.deepEqual(m.starters.map(s => s.id).sort(), STARTERS.map(s => s.id).sort());
  assert.deepEqual(m.passiveOffers.map(s => s.id).sort(), PASSIVES.map(s => s.id).sort());
  assert.ok(m.slots.every(slot => !("buy" in slot)));
  const basePrice = preview.price(draft);
  for (const o of [...m.starters, ...m.passiveOffers, ...m.slots[1].upgrades]) {
    const nextPrice = preview.price(o.build);
    assert.equal(o.price, Math.max(0, nextPrice - basePrice));
    assert.equal(o.refund, nextPrice < basePrice ? Math.floor((ctx.balance.credits.sellRefund ?? 0) * (basePrice - nextPrice)) : 0);
    assert.ok(!o.build.programs?.some(p => p.id === "uplink"));
    assert.equal(o.lock, null);
  }
  const stat = m.stats.find(s => s.id === "weapon");
  assert.equal(stat?.level, 1);
  assert.equal(stat?.value, ctx.balance.operative.attack.damage + ctx.balance.augments.weapon.perLevel);
  assert.equal(stat?.next?.price, preview.price({ ...draft, augments: { weapon: 2 } }) - basePrice);
  assert.ok(stat?.prev && stat.prev.refund > 0 && stat.prev.price === 0, "levelled stat exposes a sell step");
  assert.equal(m.stats.find(s => s.id === "attackRange")?.prev, null, "level 0 stat has no sell step");
});

test("starter cards show live scaled readouts and timed recharge before purchase", () => {
  const model = characterModel(plan, { credits: 0, canShop: true }, false);
  const facts = Object.fromEntries(model.starters.map(offer => [offer.id, offer.facts.map(fact => [fact.label, fact.value])]));
  assert.deepEqual(
    { needle: facts.needle, contact: facts.contact, ripple: facts.ripple, buffer: facts.buffer, stride: facts.stride },
    {
      needle: [["Damage", "20 + 40% Compute = 20"], ["Recharge", "16 s"]],
      contact: [["Damage", "20 + 30% Weapon power = 39.5"], ["Recharge", "15 s"]],
      ripple: [["Damage", "20 + 35% Compute = 20"], ["Recharge", "13 s"]],
      buffer: [["Shield", "20 + 30% Compute + 4% Max integrity = 44"], ["Recharge", "17 s"]],
      stride: [["Distance", "3 m"], ["Recharge", "18 s"]],
    },
  );

  const needle = model.starters.find(offer => offer.id === "needle");
  assert.ok(needle);
  const installed = characterPlan(ctx.balance, needle.build, preview, [needle.spell.id]);
  assert.equal(installed.slots[0].values.find(v => v.param === "amount")?.breakdown.text, "20 + 40% Compute = 20");
  assert.equal(installed.slots[0].offers.find(offer => offer.name === "Damage" && offer.direction === "up")?.before, "20");
  assert.equal(installed.slots[0].offers.find(offer => offer.name === "Recharge" && offer.direction === "up")?.before, "16 s");
});

test("installed attack passives appear in passives list with their own steps and removal", () => {
  const split = PASSIVES.find(p => p.id === "splitfire")!;
  const withPassive = { augments: { weapon: 1 }, programs: [STARTERS[0], split] };
  const p = characterPlan(ctx.balance, withPassive, preview, [STARTERS[0].id, null]);
  assert.equal(p.passives.length, 1);
  assert.equal(p.passives[0].id, "splitfire");
  assert.ok(p.passives[0].offers.some(o => o.name === "Extra targets" && o.direction === "up"));
  assert.ok(p.passives[0].offers.some(o => o.kind === "programRemove" && o.refund > 0));
});

test("income unlocks exactly at the price, base and pending locks apply to stats, buys and upgrades", () => {
  const model = (credits: number, canShop: boolean, pending: boolean) => characterModel(plan, { credits, canShop }, pending);
  const cost = plan.starters[0].price;
  assert.equal(model(cost - 1, true, false).starters[0].lock, "Need 1 CR");
  assert.equal(model(cost, true, false).starters[0].lock, null);
  for (const [m, reason] of [[model(9000, false, false), "Return to base"], [model(9000, true, true), "Pending"]] as const) {
    assert.ok(m.starters.every(starter => starter.lock === reason));
    assert.equal(m.stats[0].next?.lock, reason);
    assert.equal(m.slots[1].upgrades[0].lock, reason);
  }
  const capped = characterPlan(ctx.balance, { augments: { weapon: ctx.balance.augments.weapon.maxLevel } }, preview, [null]);
  assert.ok(capped.stats.find(s => s.id === "weapon")?.next, "levels go on beyond the reference level");
  assert.ok(capped.stats.find(s => s.id === "weapon")?.prev);
});

test("a matching revision from another buyer only confirms the actual normalized build", () => {
  const normalized = preview.validate(STARTERS[0]).program?.def;
  assert.ok(normalized);
  assert.ok(matchesPurchase(draft, { augments: { weapon: 1, compute: 0 }, programs: [normalized] }, preview));
  assert.ok(!matchesPurchase(draft, { ...draft, augments: { weapon: 2 } }, preview));
  assert.ok(!matchesPurchase(draft, { ...draft, programs: [{ ...normalized, name: "Other" }] }, preview));
  assert.ok(!matchesPurchase(draft, { ...draft, programs: [STARTERS[1]] }, preview));
});

test("the HUD shop signal follows the cheapest available up-offer at its quoted price", () => {
  const quoted = (_build: BuildRequest, estimate: number) => estimate + 10;
  const wallet = { credits: 5000, canShop: true };
  const model = characterModel(plan, wallet, false, quoted);
  const prices = [
    ...model.stats.flatMap(stat => stat.next ? [stat.next.price] : []),
    ...model.starters.map(starter => starter.price),
    ...model.passiveOffers.map(passive => passive.price),
    ...model.slots.flatMap(slot => slot.upgrades.filter(u => u.direction === "up").map(upgrade => upgrade.price)),
  ];
  const minimum = Math.min(...prices);
  assert.ok(!canAffordPurchase(plan, { ...wallet, credits: minimum - 1 }, false, quoted));
  assert.ok(canAffordPurchase(plan, { ...wallet, credits: minimum }, false, quoted));
  assert.ok(!canAffordPurchase(plan, wallet, true, quoted));
  assert.ok(!canAffordPurchase(plan, { ...wallet, canShop: false }, false, quoted));
});

test("a full build has no starter or passive offers even if a key is empty", () => {
  const balance = { ...ctx.balance, programs: { ...ctx.balance.programs, maxProgramsPerBuild: 1 } };
  const capped = createPreview(balance, ctx.pricingData, ctx.windowTicks, ctx.teamSize);
  const m = characterModel(characterPlan(balance, draft, capped, [draft.programs[0].id, null]), { credits: 500, canShop: true }, false);
  assert.deepEqual(m.starters, []);
  assert.deepEqual(m.passiveOffers, []);
  assert.equal(m.slots[1].spell, null);
});

test("the slot shortcut uses the quoted Needle offer, its unique id and its purchase lock", () => {
  const model = characterModel(plan, { canShop: true, credits: 0 }, false, () => 17);
  assert.equal(model.quickStarter, model.starters.find(offer => offer.id === "needle"));
  assert.equal(model.quickStarter?.spell.id, "needle-2");
  assert.equal(model.quickStarter?.lock, "Need 17 CR");
  assert.equal(characterModel({ ...plan, starters: [] }, { canShop: true, credits: 0 }, false).quickStarter, null);
});
