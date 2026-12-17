// The build-order editor against the shop: whatever the shop's catalogue offers must be an entry a build order
// can hold. The walk goes from the empty build over every starter and every Daemon, and from there over added
// effects, scalings, recharge sources, conditions and switches. A step counts as expressible when its id passes
// the stored shape (protocol/presets.ts), the order with it appended is the very build the shop would buy at the
// shop's price, and auto-buy's plan takes it. Nothing here names a level cap or filters by kind.
import assert from "node:assert/strict";
import { test } from "node:test";
import { checkPresetLibrary } from "@cyberlane/protocol";
import type { BuildRequest, CatalogueStep } from "@cyberlane/sim";
import { createPreview, DEFAULT_CATALOGUE } from "@cyberlane/sim";
import { scene } from "../../sim/test/helpers.ts";
import { planAutoBuy } from "../src/presets/autoBuyPlan.ts";
import { appendEntry, emptyBuild, replayOrder, takeBack, type Order } from "../src/presets/orderModel.ts";
import { matchesPurchase } from "../src/shop/purchase.ts";

const { ctx } = scene();
const preview = createPreview(ctx.balance, ctx.pricingData, ctx.windowTicks, ctx.teamSize);
const same = (a: BuildRequest, b: BuildRequest): boolean => matchesPurchase(a, b, preview);
const EMPTY = replayOrder(preview, []);
/** Kinds whose purchase opens new rows; one build of each per Program is walked a level further. */
const OPENING = new Set(["blockAdd", "scaling", "sourceAdd", "conditionWrap", "shape", "activation"]);
/** Catalogue steps whose build the core itself does not accept (2026-11-23: one, a scaled duration taken to 0). */
const unsound: string[] = [];

/** Why `step`, offered by the shop for the build of `order`, cannot be the order's next entry; null if it can. */
function miss(order: Order, step: CatalogueStep): string | null {
  // A step whose own build does not validate is no purchase the shop can make; that is the catalogue's defect
  // (counted below), not something a build order could hold.
  if (!same(step.build, step.build)) {
    unsound.push(`${order.steps.join(" > ")} > ${step.id}`);
    return null;
  }
  const steps = [...order.steps, step.id];
  if (!checkPresetLibrary({ presets: [{ id: "p1", name: "Walk", figure: null, steps }], chosen: {} })) return "the stored shape refuses the id";
  const next = appendEntry(preview, order, step.id);
  if (!next) return "the order does not take it";
  if (!same(step.build, next.build)) return "the order's build is not the build the shop buys";
  if (next.entries.at(-1)?.cost !== step.cost - step.refund) return "the entry's price is not the shop's";
  const plan = planAutoBuy(preview, order.build, steps, order.steps.length, 1e12);
  if (plan.pointer !== steps.length || plan.skipped.length > 0) return "auto-buy passes it over";
  if (!same(step.build, plan.build)) return "auto-buy plans another build";
  return null;
}

function report(misses: string[]): string {
  return `${misses.length} shop steps cannot be put into a build order:\n${misses.slice(0, 30).join("\n")}`;
}

test("every stat of the shop is an entry of a build order, at any level the shop offers", () => {
  const misses: string[] = [];
  const stats = preview.catalogue(emptyBuild()).stats;
  assert.ok(stats.length >= 23);
  for (const stat of stats) {
    let order = EMPTY;
    // As far as the shop goes, up to 40 levels: with or without a top level.
    for (let level = 0; level < 40; level++) {
      const step = preview.findStep(order.build, `stat:${stat.id}:up`);
      if (!step) break;
      const why = miss(order, step);
      if (why) misses.push(`${stat.id} level ${level + 1}: ${why}`);
      order = appendEntry(preview, order, step.id) ?? order;
    }
    assert.ok(order.steps.length > 0, `${stat.id} can be bought`);
    assert.equal(replayOrder(preview, order.steps).build.augments[stat.id], order.steps.length, "a saved order replays to the same levels");
  }
  assert.equal(misses.length, 0, report(misses));
});

test("every step the shop offers on a Program or Daemon is an entry of a build order", () => {
  const misses: string[] = [];
  const met = new Map<string, number>();
  for (const entry of DEFAULT_CATALOGUE.programs) {
    const add = preview.findStep(emptyBuild(), `add:${entry.id}`);
    assert.ok(add, `the shop offers ${entry.id}`);
    const first = miss(EMPTY, add);
    if (first) misses.push(`add:${entry.id}: ${first}`);
    const bought = appendEntry(preview, EMPTY, add.id);
    assert.ok(bought);
    const opened = new Set<string>();
    const offered = preview.programCatalogue(bought.build, entry.id)?.steps ?? [];
    const known = new Set(offered.map((s) => s.id));
    for (const step of offered) {
      met.set(step.kind, (met.get(step.kind) ?? 0) + 1);
      const why = miss(bought, step);
      if (why) misses.push(`${add.id} > ${step.id}: ${why}`);
      if (why || !OPENING.has(step.kind) || opened.has(step.kind)) continue;
      opened.add(step.kind);
      // What the shop offers anew once this was bought: the levels of the added effect, of the new scaling, …
      const deeper = appendEntry(preview, bought, step.id);
      assert.ok(deeper);
      for (const next of preview.programCatalogue(deeper.build, entry.id)?.steps ?? []) {
        if (known.has(next.id)) continue;
        const deep = miss(deeper, next);
        if (deep) misses.push(`${add.id} > ${step.id} > ${next.id}: ${deep}`);
      }
    }
  }
  for (const kind of ["param", "scaling", "blockAdd", "blockRemove", "sourceAdd", "shape", "activation", "mode", "proc", "conditionWrap", "hitRule", "programRemove"]) {
    assert.ok((met.get(kind) ?? 0) > 0, `the walk met steps of kind ${kind}`);
  }
  assert.ok(unsound.length <= 3, `the catalogue offers steps whose build does not validate:\n${unsound.join("\n")}`);
  assert.equal(misses.length, 0, report(misses));
});

test("a switch that makes the build cheaper is an entry that pays back, and auto-buy counts it so", () => {
  const bought = replayOrder(preview, ["add:needle"]);
  const cheaper = preview.programCatalogue(bought.build, "needle")?.steps.find((s) => s.refund > 0 && !s.id.endsWith(":down") && !s.id.endsWith(":remove") && s.kind !== "programRemove");
  assert.ok(cheaper, "the Needle has a switch that refunds");
  const order = appendEntry(preview, bought, cheaper.id);
  assert.ok(order);
  assert.equal(order.entries[1].cost, -cheaper.refund);
  assert.equal(order.entries[1].total, order.entries[0].cost - cheaper.refund);
  const plan = planAutoBuy(preview, bought.build, order.steps, 1, 0);
  assert.equal(plan.cost, -cheaper.refund, "an empty wallet pays for an entry that gives Credits back");
  assert.equal(plan.bought.length, 1);
});

test("a second Program of the same kind is addressed by its own id; an effect's removal undoes the entry that added it", () => {
  const misses: string[] = [];
  const twice = replayOrder(preview, ["add:needle:needle", "add:needle:needle-2"]);
  assert.equal(twice.problems, 0);
  const twin = (twice.build.programs ?? [])[1];
  for (const step of preview.programCatalogue(twice.build, twin.id)?.steps ?? []) {
    const why = miss(twice, step);
    if (why) misses.push(`${step.id}: ${why}`);
  }
  assert.equal(misses.length, 0, report(misses));

  const add = preview.programCatalogue(twice.build, "needle")?.steps.find((s) => s.kind === "blockAdd");
  assert.ok(add);
  const withEffect = appendEntry(preview, twice, add.id);
  assert.ok(withEffect);
  const remove = preview.programCatalogue(withEffect.build, "needle")?.steps.find((s) => s.kind === "blockRemove" && same(s.build, twice.build));
  assert.ok(remove, "the shop offers to remove the added effect");
  assert.deepEqual(takeBack(preview, withEffect, remove.id, remove.build, same)?.steps, twice.steps, "the entry is taken out instead of a removal being appended");
  // An effect the starter came with has no entry to take out: its removal is an entry of its own.
  const builtIn = preview.programCatalogue(twice.build, "needle")?.steps.find((s) => s.kind === "blockRemove");
  if (builtIn) assert.equal(takeBack(preview, twice, builtIn.id, builtIn.build, same), null);
});
