import assert from "node:assert/strict";
import { test } from "node:test";
import { ViewDecoder, ViewEncoder, decodeServerMessage, encodeMessage, roundDeep, wireView } from "@cyberlane/protocol";
import { deepShopBuild } from "../scripts/shopFixture.ts";
import { matchesPurchase } from "../src/shop/purchase.ts";
import { createPreview, DEFAULT_CATALOGUE } from "@cyberlane/sim";
import { scene, view } from "../../sim/test/helpers.ts";
import { characterPlan } from "../src/shop/characterModel.ts";
import { remainingSellLocks, restrictedEdits } from "../src/shop/sellLock.ts";
import { additionInfo } from "../src/shop/sheetCopy.ts";
import { statIconTile } from "../src/shop/sheetIcons.ts";

const { ctx } = scene();
const preview = createPreview(ctx.balance, ctx.pricingData, ctx.windowTicks, ctx.teamSize);

test("Body and the three interference mechanics preserve the catalogue's metadata", () => {
  const empty = { augments: {}, programs: [] };
  const plan = characterPlan(ctx.balance, empty, preview, []);
  assert.equal(plan.stats.length, 23);
  for (const stat of plan.stats) {
    const meta = DEFAULT_CATALOGUE.stats[stat.id];
    assert.deepEqual([stat.group, stat.summary, stat.counterplay], [meta.group, meta.description, meta.counterplay]);
  }
  const icons = ["critChance", "lifesteal", "kineticPen", "techPen", "healPower", "rechargeHaste"].map(statIconTile);
  assert.ok(icons.every(Boolean));
  assert.equal(new Set(icons).size, 6);
  for (const id of ["signalcopy", "targetredirect", "campcommand"]) {
    const program = DEFAULT_CATALOGUE.programs.find(p => p.id === id)!;
    const offer = plan.starters.find(p => p.id === id)!;
    assert.deepEqual([offer.family, offer.summary, offer.counterplay], [program.family, program.description, program.counterplay]);
  }
  for (const rule of DEFAULT_CATALOGUE.additions) {
    assert.deepEqual(additionInfo({ id: `prog:test:root:onComplete:add:${rule.id}`, block: rule.node.block }), {
      family: rule.family, copy: { summary: rule.description, counterplay: rule.counterplay },
    });
  }
});

test("the editor identifies locked removals, shape swaps and downgrades while allowing upgrades", () => {
  const build = preview.findStep({ augments: {}, programs: [] }, "add:needle")!.build;
  const catalogue = preview.programCatalogue(build, "needle")!;
  for (const kind of ["programRemove", "shape", "activation"]) {
    const step = catalogue.steps.find(s => s.kind === kind)!;
    assert.deepEqual(restrictedEdits(build, step.build, preview), ["needle"]);
  }
  const up = catalogue.steps.find(s => s.field === "amount.flat" && s.direction === "up")!;
  assert.deepEqual(restrictedEdits(build, up.build, preview), []);
  assert.deepEqual(restrictedEdits(up.build, build, preview), ["needle"]);
  assert.deepEqual(restrictedEdits(build, preview.findStep(build, "add:chargedarc")!.build, preview), []);
});

test("a confirmed sub-cent scaling step survives the first wire snapshot after reconnect", () => {
  const base = deepShopBuild(preview);
  const down = preview.programCatalogue(base, "needle")!.steps.find(s =>
    s.block === "cc.slow" && s.scalesParam === "pct" && s.scaleStat === "attackRange" && s.direction === "down");
  assert.equal(down?.before, "0.5% per m");
  const match = scene();
  const initial = view(match, 0);
  initial.self.build = { augments: base.augments, programs: base.programs! };
  const { snapshot, events } = wireView(initial);
  const message = decodeServerMessage(encodeMessage(new ViewEncoder().message(snapshot, events)));
  assert.ok(message?.t === "view" && message.key);
  const reconnected = new ViewDecoder().apply(message);
  assert.ok(reconnected);
  assert.deepEqual(reconnected.self.build, initial.self.build);
  assert.ok(matchesPurchase(base, reconnected.self.build, preview));
  assert.equal(matchesPurchase(base, roundDeep(base), preview), false);
});

test("sell lock shows the final partial second and expires on the rule tick", () => {
  const match = scene({ uplink: true });
  const snapshot = view(match, 0);
  const slot = snapshot.self.programs[0];
  const rate = match.ctx.rules.tickRate;
  slot.sellLockedUntil = snapshot.tick + 45 * rate;
  assert.deepEqual(remainingSellLocks(snapshot, rate), { [slot.id]: 45 });
  snapshot.tick = slot.sellLockedUntil - 1;
  assert.deepEqual(remainingSellLocks(snapshot, rate), { [slot.id]: 1 });
  snapshot.tick++;
  assert.deepEqual(remainingSellLocks(snapshot, rate), {});
});
