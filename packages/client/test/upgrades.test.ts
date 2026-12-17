import assert from "node:assert/strict";
import { test } from "node:test";
import { createPreview } from "@cyberlane/sim";
import { scene } from "../../sim/test/helpers.ts";
import { PASSIVES, STARTERS } from "../src/shop/starters.ts";
import { upgrades } from "../src/shop/upgrades.ts";
import { clone, isNode, nodeAt } from "../src/shop/editorModel.ts";

const { ctx } = scene({ uplink: true });
const preview = createPreview(ctx.balance, ctx.pricingData, ctx.windowTicks, ctx.teamSize);

for (const seed of [...STARTERS, ...PASSIVES]) {
  test(seed.id + ": every offered catalogue step compiles, preserves its source and prices consistently", () => {
    const original = clone(seed);
    const cost = preview.price({ augments: {}, programs: [seed] });
    assert.ok(cost >= preview.coefficient("programFloor"), `${seed.id} costs at least programFloor`);
    const offers = upgrades(seed, preview);
    assert.ok(offers.length >= 2, `${seed.id} offers steps`);
    assert.equal(new Set(offers.map(o => o.id)).size, offers.length);
    for (const o of offers) {
      const next = o.apply(seed);
      assert.deepEqual(preview.validate(next).errors, [], o.id);
      const nextPrice = preview.price({ augments: {}, programs: [next] });
      assert.equal(o.cost, Math.max(0, nextPrice - cost), o.id);
      assert.equal(o.refund, nextPrice < cost ? Math.floor((ctx.balance.credits.sellRefund ?? 0) * (cost - nextPrice)) : 0, o.id);
      assert.notDeepEqual(next, seed);
      assert.notEqual(o.before, o.after);
    }
    assert.deepEqual(seed, original);
  });
}

for (const seed of STARTERS) {
  test(seed.id + ": ten successive up-steps on the normalised definition remain purchasable", () => {
    let def = seed;
    for (let i = 0; i < 10; i++) {
      const normalized = preview.validate(def).program?.def;
      assert.ok(normalized);
      const choices = upgrades(normalized, preview).filter(c => c.direction === "up");
      assert.ok(choices.length);
      const next = choices[(3 * i + 1) % choices.length].apply(normalized);
      assert.ok(preview.price({ augments: { compute: 1 }, programs: [next] }) >= 0);
      def = next;
    }
    assert.deepEqual(preview.validate(def).errors, []);
  });
}

test("recharge and charges stop stepping up at their bounds and flat damage keeps scaling", () => {
  const shot = clone(STARTERS[0]);
  const charges = nodeAt(shot, "root.charges");
  const time = nodeAt(shot, "root.charges.sources[0]");
  const effect = nodeAt(shot, "root.do[0].onHit[0]");
  assert.ok(isNode(charges) && isNode(time) && isNode(effect));
  charges.max = 10;
  time.seconds = 0.5;
  effect.amount = { flat: 25, compute: 0.6 };
  const options = upgrades(shot, preview);
  assert.ok(!options.some(o => o.direction === "up" && ["Recharge", "Charges"].includes(o.label)));
  assert.ok(options.some(o => o.direction === "down" && o.label === "Charges"), "capped charges can still step down");
  const damage = options.find(o => o.label === "Damage" && o.direction === "up");
  assert.ok(damage);
  const next = nodeAt(damage.apply(shot), "root.do[0].onHit[0]");
  assert.ok(isNode(next));
  assert.deepEqual(next.amount, { flat: 40, compute: 0.6 });
});
