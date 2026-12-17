import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { dirname, resolve } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import { BLOCKS, createPreview, DEFAULT_CATALOGUE, type BuildRequest } from "@cyberlane/sim";
import { scene } from "../../sim/test/helpers.ts";
import { characterModel, characterPlan } from "../src/shop/characterModel.ts";
import { Checkout } from "../src/shop/purchase.ts";
import { HoldRepeater, HOLD_DELAY_MS, HOLD_INTERVAL_MS } from "../src/shop/sheetHold.ts";
import { blockIconTile, FALLBACK_STAT_ICON, passiveIconTile, statIconSpec, statIconTile, stepIconTile } from "../src/shop/sheetIcons.ts";

import { buildSheetViewModel, computePips, createSheetUiState, humanizeGroup } from "../src/shop/sheetModel.ts";
import { findSheetStep, toggleSheetRow } from "../src/shop/sheetNav.ts";
import { PASSIVES, STARTERS } from "../src/shop/starters.ts";

const here = dirname(fileURLToPath(import.meta.url));
const repo = resolve(here, "../../..");
const { ctx } = scene({ uplink: true });
const preview = createPreview(ctx.balance, ctx.pricingData, ctx.windowTicks, ctx.teamSize);
const KEYS = ["Q", "W", "E", "R", "D", "F", "1", "2", "3", "4", "5", "6"];
const slotKey = (i: number) => KEYS[i] ?? `S${i + 1}`;

test("body stats (17) are grouped dynamically, chassis explains benefits & hitbox cost, and unknown future stats use fallback", () => {
  const plan = characterPlan(ctx.balance, { augments: { weapon: 2, chassis: 6 }, programs: [] }, preview, [null, null, null, null, null, null]);
  assert.equal(plan.stats.length, Object.keys(DEFAULT_CATALOGUE.stats).length);
  const chassis = plan.stats.find(s => s.id === "chassis");
  assert.ok(chassis && chassis.rowHint, "chassis has an inline benefits/trade-off hint");
  assert.match(chassis.rowHint, /Integrity.*hitbox/i);
  assert.match(chassis.counterplay, /hitbox/i);

  const futurePlan = {
    ...plan,
    stats: [
      ...plan.stats,
      {
        id: "futureMass",
        label: "Future mass",
        unit: "kg",
        group: "physique_scale",
        level: 1,
        maxLevel: 4,
        value: 80,
        perLevel: 10,
        next: null,
        prev: null,
        detail: "Future mass (+10 kg/lv · max 4)",
        summary: "Test future stat.",
        counterplay: "Test counterplay.",
        rowHint: null,
      },
    ],
  };
  const m = characterModel(futurePlan, { credits: 500, canShop: true }, false);
  const vm = buildSheetViewModel(m, slotKey, "B", createSheetUiState(), null, null);

  assert.deepEqual(vm.bodyGroups.map(g => g.id), ["offence", "defence", "utility", "resources", "physique_scale"]);
  assert.equal(vm.bodyGroups[4].label, "Physique scale");
  assert.equal(vm.chassisLevel, 6);
  assert.ok(vm.chassisBonusHp > 0);
  assert.deepEqual(statIconSpec("futureMass"), FALLBACK_STAT_ICON);
  assert.notDeepEqual(statIconSpec("chassis"), FALLBACK_STAT_ICON);
  assert.notDeepEqual(statIconSpec("resilience"), FALLBACK_STAT_ICON);
  assert.equal(humanizeGroup("body_size"), "Body size");
});

test("level pips distinguish tiers cleanly for high-cap stats and small-cap stats", () => {
  assert.deepEqual(computePips(0, 30), { total: 5, filled: 0, tier: 0 });
  assert.deepEqual(computePips(1, 30), { total: 5, filled: 1, tier: 0 });
  assert.deepEqual(computePips(5, 30), { total: 5, filled: 5, tier: 0 });
  assert.deepEqual(computePips(6, 30), { total: 5, filled: 1, tier: 1 });
  assert.deepEqual(computePips(2, 4), { total: 4, filled: 2, tier: 0 });
});

test("equipped program exposes shape/mode/hit selectors, recharge sources list, scaling readout, and sells at base", () => {
  const contact = STARTERS.find(s => s.id === "contact")!;
  const needle = STARTERS.find(s => s.id === "needle")!;
  const draft: BuildRequest = { augments: { weapon: 2 }, programs: [contact, needle] };
  const plan = characterPlan(ctx.balance, draft, preview, [contact.id, needle.id, null, null]);
  const ui = createSheetUiState();
  ui.expandedPrograms.add(contact.id);
  ui.expandedPrograms.add(needle.id);

  const m = characterModel(plan, { credits: 5000, canShop: true }, false);
  const vm = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  const slot = vm.programSlots[0];
  assert.equal(slot.kind, "equipped");
  assert.equal(slot.headerDownSells, true, "at base, header minus sells the Program");
  assert.equal(slot.headerDown?.kind, "programRemove");
  assert.ok((slot.headerDown?.refund ?? 0) > 0);
  assert.equal(slot.headerUp?.name, "Damage");

  // Shape and Activation Mode appear as dedicated selectors, never anonymous step pairs.
  const shapeSel = slot.selectors.find(s => s.kind === "shape");
  const modeSel = slot.selectors.find(s => s.kind === "activation");
  assert.ok(shapeSel && shapeSel.options.length >= 5, "Shape selector lists alternative shapes");
  assert.ok(modeSel && modeSel.options.length >= 4, "Activation mode selector lists alternative modes");
  assert.equal(slot.activeRows.some(r => r.pair.kind === "shape" || r.pair.kind === "activation"), false);

  // Needle (del.line) also gets a Hit rule selector, and its Damage effect exposes Damage type selector.
  const needleSlot = vm.programSlots[1];
  assert.equal(needleSlot.kind, "equipped");
  assert.ok(needleSlot.selectors.some(s => s.kind === "hitRule"), "line delivery exposes Hit rule selector");
  const needleDmg = needleSlot.effects.find(e => e.block === "dmg.direct");
  assert.ok(needleDmg && needleDmg.selectors.some(s => s.kind === "mode"), "damage effect exposes Damage type selector");

  // Recharge sources appear as a dedicated list with add/remove support.
  assert.equal(slot.rechargeSources.length, 1);
  assert.equal(slot.rechargeSources[0].block, "rch.time");
  assert.ok(slot.rechargeChoices.length >= 6, "remaining recharge sources offered under add source");

  // Adding two recharge sources reaches 3 sources and enables removing them for a refund.
  const hitChoice = slot.rechargeChoices.find(c => c.block === "rch.hit")!;
  const plan2 = characterPlan(ctx.balance, hitChoice.offer.build, preview, [contact.id, needle.id, null, null]);
  const vm2 = buildSheetViewModel(characterModel(plan2, { credits: 5000, canShop: true }, false), slotKey, "B", ui, null, null);
  const slot2 = vm2.programSlots[0];
  assert.equal(slot2.kind, "equipped");
  assert.equal(slot2.rechargeSources.length, 2);
  assert.ok(slot2.rechargeSources.some(r => r.block === "rch.hit" && r.remove !== null), "added recharge source is removable");

  const contactDmg = slot.effects.find(e => e.block === "dmg.direct");
  assert.ok(contactDmg, "Contact exposes Damage as an expandable effect row");
  const damageRow = contactDmg.params.find(r => r.pair.field === "amount.flat");
  assert.ok(damageRow, "flat damage is a level row inside the Damage effect");
  assert.match(damageRow.pair.resolved ?? "", /20 \+ 30% Weapon power = 44/);
  assert.ok(damageRow.activeScaling.some(s => s.pair.field === "amount.weaponPower"), "invested scaling attaches directly to Damage");
  assert.ok(damageRow.availableScaling.length >= 4, "uninvested scalings fold under Damage's own + scaling drawer");
  assert.ok(slot.additionGroups.length >= 4, "block additions grouped by buyable.md families");

  // Upgrading primary step shifts header minus from selling to stepping back toward base.
  const upgradedDraft = slot.headerUp!.build;
  const planUp = characterPlan(ctx.balance, upgradedDraft, preview, [contact.id, needle.id, null, null]);
  const vmUp = buildSheetViewModel(characterModel(planUp, { credits: 5000, canShop: true }, false), slotKey, "B", ui, null, null);
  const slotUp = vmUp.programSlots[0];
  assert.equal(slotUp.kind, "equipped");
  assert.equal(slotUp.headerDownSells, false, "above base, header minus steps back toward base");
  assert.equal(slotUp.investedLevel, 2);
});

test("all 18 passives have unique icons on disk, expand into step pairs, and group by family", () => {
  const split = PASSIVES.find(p => p.id === "splitfire")!;
  const draft: BuildRequest = { augments: {}, programs: [split] };
  const plan = characterPlan(ctx.balance, draft, preview, [null, null, null, null]);
  const ui = createSheetUiState();
  const m = characterModel(plan, { credits: 1000, canShop: true }, false);

  const collapsedVm = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  assert.equal(collapsedVm.passives.length, 1);
  assert.equal(collapsedVm.passives[0].expanded, false);
  assert.equal(collapsedVm.addPassiveOpen, false);
  assert.equal(collapsedVm.totalPassiveOffers, PASSIVES.length);

  // Every catalogue passive resolves to a distinct tile and every shop/* tile file exists on disk.
  const tiles = PASSIVES.map(p => passiveIconTile(p.id));
  assert.ok(tiles.every(Boolean), "every catalogue passive has a mapped tile");
  assert.equal(new Set(tiles).size, PASSIVES.length, "passive icons are unique");
  for (const t of tiles) {
    if (t && t.startsWith("shop/")) {
      assert.ok(existsSync(resolve(repo, "art/icons/shop", `${t.slice(5)}.png`)), `missing icon file for ${t}`);
    }
  }
  for (const id of Object.keys(BLOCKS)) {
    const t = blockIconTile(id);
    if (t.startsWith("shop/")) {
      assert.ok(existsSync(resolve(repo, "art/icons/shop", `${t.slice(5)}.png`)), `missing block icon file for ${id} -> ${t}`);
    }
  }
  assert.equal(passiveIconTile("future_daemon"), null);
  assert.ok(stepIconTile("unknown.block", "unknown_field", "param").includes("/"));

  ui.expandedPrograms.add(split.id);
  ui.addPassiveOpen = true;
  const openVm = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  assert.equal(openVm.passives[0].expanded, true);
  assert.equal(openVm.passives[0].headerUp?.name, "Extra targets");
  assert.match(openVm.passives[0].summary, /extra|nearby|bolt|volley/i, "Split Fire describes del.split, not generic dmg.direct");
  assert.ok(openVm.passiveGroups.length >= 3, "passives grouped into families");
});

test("every reachable entry in the core catalogue has a readable label, summary, and counterplay", () => {
  const emptyPlan = characterPlan(ctx.balance, { augments: {}, programs: [] }, preview, [null, null, null, null]);
  const emptyVm = buildSheetViewModel(characterModel(emptyPlan, { credits: 10000, canShop: true }, false), slotKey, "B", createSheetUiState(), null, null);

  for (const g of emptyVm.bodyGroups) {
    assert.ok(g.label.length > 0, `group ${g.id} has label`);
    for (const s of g.rows) {
      assert.ok(s.label.length > 0 && !/[._]/.test(s.label), `stat ${s.id} label: ${s.label}`);
      assert.ok(s.summary.length > 10, `stat ${s.id} summary`);
      assert.ok(s.counterplay.length > 10, `stat ${s.id} counterplay`);
    }
  }
  for (const entry of [...emptyPlan.starters, ...emptyPlan.passiveOffers]) {
    assert.ok(entry.name.length > 0, `program ${entry.id} has name`);
    assert.ok(entry.summary.length > 10 && !/`/.test(entry.summary), `program ${entry.id} summary: ${entry.summary}`);
    assert.ok(entry.counterplay.length > 10 && !/`/.test(entry.counterplay), `program ${entry.id} counterplay: ${entry.counterplay}`);
  }

  // Probe representative starters spanning active, channel, shield, summon, signature, and passive Daemons.
  const probes = ["needle", "contact", "buffer", "turret", "revive", "splitfire", "safetynet"];
  for (const id of probes) {
    const def = DEFAULT_CATALOGUE.programs.find(p => p.id === id)!.def;
    const draft: BuildRequest = { augments: { weapon: 2 }, programs: [def] };
    const isPassive = DEFAULT_CATALOGUE.programs.find(p => p.id === id)!.kind === "passive";
    const plan = characterPlan(ctx.balance, draft, preview, isPassive ? [null, null, null, null] : [def.id, null, null, null]);
    const ui = createSheetUiState();
    ui.expandedPrograms.add(def.id);
    ui.openAddEffects.add(def.id);
    ui.openRechargeAdd.add(def.id);
    const vm = buildSheetViewModel(characterModel(plan, { credits: 10000, canShop: true }, false), slotKey, "B", ui, null, null);
    const eq = isPassive ? vm.passives[0] : vm.programSlots.find(s => s.kind === "equipped")!;
    assert.equal(eq.kind, "equipped");
    for (const sel of eq.selectors) {
      assert.ok(sel.label.length > 0 && sel.current.length > 0, `${id} selector ${sel.selectorKey}`);
      for (const opt of sel.options) {
        assert.ok(opt.label.length > 0 && opt.copy.summary.length > 8 && opt.copy.counterplay.length > 8, `${id} opt ${opt.rowKey}`);
      }
    }
    for (const r of [...eq.activeRows, ...eq.uninvestedScalingRows]) {
      assert.ok(r.pair.label.length > 0 && !/`/.test(r.copy.summary), `${id} step ${r.rowKey}`);
    }
    for (const a of eq.additionRows) {
      assert.ok(a.offer.name.length > 0 && a.copy.summary.length > 8 && a.copy.counterplay.length > 8, `${id} add ${a.rowKey}`);
    }
    const addKeys = eq.additionRows.map(a => `${a.offer.kind}|${a.offer.block}|${a.offer.name}|${a.offer.after}`);
    assert.equal(new Set(addKeys).size, addKeys.length, `${id} additions are deduplicated across nested slots`);
    for (const rc of eq.rechargeChoices) {
      assert.ok(rc.label.length > 0 && rc.copy.summary.length > 8 && rc.copy.counterplay.length > 8, `${id} rch ${rc.rowKey}`);
    }
  }
});

test("search filters across names, descriptions, and counterplay, expanding matching drawers", () => {
  const needle = STARTERS.find(s => s.id === "needle")!;
  const plan = characterPlan(ctx.balance, { augments: {}, programs: [needle] }, preview, [needle.id, null, null, null]);
  const m = characterModel(plan, { credits: 1000, canShop: true }, false);
  const ui = createSheetUiState();
  ui.query = "slow";

  const vm = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  const eq = vm.programSlots.find(s => s.kind === "equipped");
  assert.ok(eq && eq.kind === "equipped");
  assert.equal(eq.expanded, true);
  assert.equal(eq.addEffectsOpen, true);
  assert.ok(eq.additionRows.some(r => r.offer.name.toLowerCase().includes("slow")));
  assert.equal(vm.addPassiveOpen, true);
  assert.ok(vm.passiveChoices.some(c => c.offer.id === "cryo"));

  // Searching a description/counterplay term ("hitbox") surfaces Chassis size in Body.
  ui.query = "hitbox";
  const vm2 = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  assert.ok(vm2.bodyGroups.some(g => g.rows.some(r => r.id === "chassis")));

  // Searching while + add effect is open keeps the drawer open and filters additions even if the Program summary matches.
  ui.expandedPrograms.add(needle.id);
  ui.openAddEffects.add(needle.id);
  ui.query = "shield";
  const vm3 = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  const eq3 = vm3.programSlots.find(s => s.kind === "equipped");
  assert.ok(eq3 && eq3.kind === "equipped");
  assert.equal(eq3.addEffectsOpen, true);
  assert.ok(eq3.additionRows.length > 0 && eq3.additionRows.every(r => [r.offer.name, r.offer.after, r.copy.summary, r.copy.counterplay].some(t => t.toLowerCase().includes("shield"))), `filtered shield additions: ${eq3.additionRows.length}`);
});

test("hold-to-repeat fires immediately, waits while pending, repeats when settled, and stops when locked", () => {
  let nextId = 1;
  const timeouts = new Map<number, () => void>();
  const intervals = new Map<number, () => void>();
  const repeater = new HoldRepeater({
    setTimeout(fn, ms) { assert.equal(ms, HOLD_DELAY_MS); const id = nextId++; timeouts.set(id, fn); return id; },
    clearTimeout(id) { timeouts.delete(id); },
    setInterval(fn, ms) { assert.equal(ms, HOLD_INTERVAL_MS); const id = nextId++; intervals.set(id, fn); return id; },
    clearInterval(id) { intervals.delete(id); },
  });

  let fires = 0;
  let pending = false;
  let affordable = true;
  repeater.start({
    rowKey: "stat:weapon", direction: "up",
    isPending: () => pending, canFire: () => affordable, fire: () => { fires++; pending = true; },
  });
  assert.equal(fires, 1);
  for (const fn of [...timeouts.values()]) fn();
  timeouts.clear();
  assert.equal(fires, 1);

  pending = false;
  repeater.notifySettled();
  assert.equal(fires, 2);

  for (const fn of [...intervals.values()]) fn();
  assert.equal(fires, 2);

  pending = false;
  affordable = false;
  for (const fn of [...intervals.values()]) fn();
  assert.equal(fires, 2);
  assert.equal(repeater.current, null);
  assert.equal(intervals.size, 0);
});

test("checkout handles protocol 5 quote, commit, refund, staleQuote, and row-attached plain-word errors", () => {
  const sent: unknown[] = [];
  const c = new Checkout(cmd => { sent.push(cmd); return sent.length; });
  const build: BuildRequest = { augments: { weapon: 1 }, programs: [] };
  c.buy({ build, revision: 1, price: 20, name: "Weapon power", rowKey: "stat:weapon" }, { credits: 100, canShop: true }, 10);
  c.ack(1, 5);
  c.event({ type: "rejected", tick: 12, seq: 5, command: "commit", reason: "staleQuote" }, 20);
  assert.equal(c.bad, true);
  assert.equal(c.rowError?.rowKey, "stat:weapon");
  assert.match(c.rowError?.text ?? "", /build changed/i);

  // Protocol 5 sell flow with refund > 0 binds refund onto commit quote.
  const emptyBuild: BuildRequest = { augments: {}, programs: [] };
  c.buy({ build: emptyBuild, revision: 2, price: 0, refund: 45, name: "Weapon power", rowKey: "stat:weapon" }, { credits: 0, canShop: true }, 30);
  c.ack(2, 6);
  c.event({ type: "quote", tick: 13, seq: 6, ok: true, cost: 0, refund: 45, price: 0, revision: 2, errors: [], reason: null }, 35);
  assert.deepEqual(sent[2], { type: "commit", build: emptyBuild, quote: { cost: 0, revision: 2, refund: 45 } });
  c.event({ type: "purchase", tick: 14, cost: 0, refund: 45, credits: 45, revision: 3 }, 40);
  assert.equal(c.rowError, null);
  assert.equal(c.feedback?.kind, "sell");
  assert.equal(c.feedback?.delta, 45);
});

test("keyboard navigation helpers expand selectors, recharge sources, drawers, and keep navRows ordered", () => {
  const needle = STARTERS.find(s => s.id === "needle")!;
  const plan = characterPlan(ctx.balance, { augments: { weapon: 1 }, programs: [needle] }, preview, [needle.id, null, null, null]);
  const m = characterModel(plan, { credits: 2000, canShop: true }, false);
  const ui = createSheetUiState();
  const vm1 = buildSheetViewModel(m, slotKey, "B", ui, null, null);

  assert.equal(findSheetStep(vm1, "stat:weapon", "up")?.offer.direction, "up");
  assert.equal(findSheetStep(vm1, "stat:weapon", "down")?.offer.direction, "down");

  assert.equal(toggleSheetRow(ui, vm1, "slot:0", true), true);
  const vm2 = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  const shapeKey = vm2.navRows.find(k => k.startsWith("sel:needle:shape:"));
  assert.ok(shapeKey, "shape selector is in navRows");
  assert.equal(toggleSheetRow(ui, vm2, shapeKey, true), true);
  const vm3 = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  const optKey = vm3.navRows.find(k => k.startsWith("selopt:needle:"));
  assert.ok(optKey, "opening shape selector adds shape options to navRows");
  assert.equal(findSheetStep(vm3, optKey, "up")?.offer.kind, "shape");

  assert.equal(toggleSheetRow(ui, vm3, "rch-toggle:needle", true), true);
  const vm4 = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  const raddKey = vm4.navRows.find(k => k.startsWith("radd:needle:"));
  assert.ok(raddKey, "opening add source adds recharge choices to navRows");
  assert.equal(findSheetStep(vm4, raddKey, "up")?.offer.kind, "sourceAdd");

  const lowM = characterModel(plan, { credits: 3, canShop: true }, false);
  const lowVm = buildSheetViewModel(lowM, slotKey, "B", createSheetUiState(), null, null);
  const emptySlot = lowVm.programSlots.find(s => s.kind === "empty");
  assert.ok(emptySlot && emptySlot.kind === "empty");
  assert.equal(emptySlot.canOpen, true);
  assert.ok(emptySlot.minPrice !== null && emptySlot.minMissing === emptySlot.minPrice - 3);
});

test("added effects (damage over time, slow, shield, heal, reveal) expand with level rows, selectors, and per-value scaling", () => {
  const needle = STARTERS.find(s => s.id === "needle")!;
  let draft: BuildRequest = { augments: { weapon: 2, compute: 2 }, programs: [needle] };
  for (const blk of ["dmg.dot", "cc.slow", "def.shield", "vis.reveal"]) {
    const step = preview.programCatalogue(draft, needle.id)?.steps.find(s => s.kind === "blockAdd" && s.block === blk);
    assert.ok(step, `catalogue offers add ${blk}`);
    draft = step.build;
  }

  const plan = characterPlan(ctx.balance, draft, preview, [needle.id, null, null, null]);
  const ui = createSheetUiState();
  ui.expandedPrograms.add(needle.id);
  const m = characterModel(plan, { credits: 5000, canShop: true }, false);
  const vm1 = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  const eq1 = vm1.programSlots[0];
  assert.equal(eq1.kind, "equipped");

  // Every base and added effect has its own expandable EffectRowView.
  for (const blk of ["dmg.direct", "dmg.dot", "cc.slow", "def.shield", "vis.reveal"]) {
    assert.ok(eq1.effects.some(e => e.block === blk), `effect row exists for ${blk}`);
  }
  const dot = eq1.effects.find(e => e.block === "dmg.dot")!;
  assert.ok(dot.remove !== null, "added dmg.dot can be removed");
  assert.ok(dot.selectors.some(s => s.kind === "mode"), "dmg.dot owns its own Damage type / Target % Integrity selectors");
  const dotAmt = dot.params.find(p => p.pair.field === "amount.flat")!;
  assert.ok(dotAmt && dotAmt.pair.up && dotAmt.pair.down, "dmg.dot Damage/s has + and - steps");
  assert.ok(dot.params.some(p => p.pair.field === "seconds"), "dmg.dot exposes Duration level row");
  assert.ok(dot.params.some(p => p.pair.field === "interval"), "dmg.dot exposes Tick interval level row");
  assert.ok(dotAmt.availableScaling.length >= 5, `dmg.dot Damage/s exposes stat scaling list (${dotAmt.availableScaling.length})`);

  // Expanding dmg.dot and its Damage/s + scaling toggle via keyboard helpers puts every scaling option in navRows.
  assert.equal(toggleSheetRow(ui, vm1, dot.rowKey, true), true);
  const vm2 = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  assert.equal(toggleSheetRow(ui, vm2, dotAmt.scalingRowKey, true), true);
  const vm3 = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  const wpKey = dotAmt.availableScaling.find(s => s.pair.field === "amount.weaponPower")!.rowKey;
  assert.ok(vm3.navRows.includes(wpKey), "per-value scaling row enters navRows when opened");
  assert.equal(findSheetStep(vm3, wpKey, "up")?.offer.kind, "scaling");

  const duration = dot.params.find(p => p.pair.field === "seconds")!;
  assert.equal(duration.availableScaling.length, 23);
  assert.ok(duration.availableScaling.some(s => s.pair.up?.scaleStat === "fireRate"));
  ui.openParamScaling.add(duration.scalingRowKey);
  ui.scalingQueries.set(duration.scalingRowKey, "attack range");
  const filtered = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  const range = duration.availableScaling.find(s => s.pair.up?.scaleStat === "attackRange")!;
  assert.ok(filtered.navRows.includes(range.rowKey));
  assert.ok(!filtered.navRows.includes(duration.availableScaling.find(s => s.pair.up?.scaleStat === "healPower")!.rowKey));
});

test("every starter family filter chip and search query resolves exact buy offers", () => {
  const plan = characterPlan(ctx.balance, { augments: {}, programs: [] }, preview, [null, null, null, null]);
  const m = characterModel(plan, { credits: 5000, canShop: true }, false);
  const ui = createSheetUiState();
  ui.openStarterSlot = 0;

  const baseVm = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  const empty = baseVm.programSlots[0];
  assert.equal(empty.kind, "empty");
  assert.ok(empty.choiceFamilies.length >= 5);

  for (const fam of ["all", ...empty.choiceFamilies.map(f => f.id)] as const) {
    ui.familyFilter.set("starters", fam);
    const vm = buildSheetViewModel(m, slotKey, "B", ui, null, null);
    const slot = vm.programSlots[0];
    assert.equal(slot.kind, "empty");
    assert.ok(slot.choiceGroups.length >= 1, `family ${fam} has choices`);
    const first = slot.choiceGroups[0].items[0];
    const hit = findSheetStep(vm, first.rowKey, "up");
    assert.equal(hit?.offer.id, first.offer.id, `family ${fam} buys ${first.offer.id}`);
    if (fam === "damage") {
      const needleItem = slot.choiceGroups[0].items.find(c => c.offer.id === "needle");
      assert.ok(needleItem, "Damage filter contains Needle");
      assert.equal(findSheetStep(vm, needleItem.rowKey, "up")?.offer.id, "needle");
    }
  }

  // Filter chip still applies cleanly alongside a search term.
  ui.familyFilter.set("starters", "damage");
  ui.query = "needle";
  const searchVm = buildSheetViewModel(m, slotKey, "B", ui, null, null);
  const sSlot = searchVm.programSlots[0];
  assert.equal(sSlot.kind, "empty");
  assert.equal(sSlot.choiceGroups[0].items[0].offer.id, "needle");
});

test("lifesteal stat gets dedicated icon on disk, copy, scaling icon, and sensible fallback group", () => {
  const tile = statIconTile("lifesteal");
  assert.equal(tile, "shop/lifesteal");
  assert.ok(existsSync(resolve(repo, "art/icons/shop/lifesteal.png")), "lifesteal icon PNG exists on disk");
  assert.equal(stepIconTile("dmg.dot", "amount.lifesteal", "scaling"), "shop/lifesteal");
  const copy = characterPlan(ctx.balance, { augments: {}, programs: [] }, preview, []).stats.find(s => s.id === "lifesteal")!;
  assert.match(copy.summary, /Integrity|damage/i);
  assert.match(copy.counterplay, /Heal reduction/i);

  const plan = characterPlan(ctx.balance, { augments: {}, programs: [] }, preview, [null, null, null, null]);
  const withLifesteal = {
    ...plan,
    stats: [
      ...plan.stats,
      {
        id: "lifesteal", label: "Lifesteal", unit: "%", group: "", level: 0, maxLevel: 10, value: 0, perLevel: 2,
        next: null, prev: null, detail: "Lifesteal (+2 %/lv · max 10)", summary: copy.summary, counterplay: copy.counterplay, rowHint: null,
      },
    ],
  };
  const vm = buildSheetViewModel(characterModel(withLifesteal, { credits: 500, canShop: true }, false), slotKey, "B", createSheetUiState(), null, null);
  const otherGroup = vm.bodyGroups.find(g => g.id === "other");
  assert.ok(otherGroup && otherGroup.rows.some(r => r.id === "lifesteal"), "stat with empty group falls back to Other");
});

test("post-use sell lock dims program sell/downgrade offers with remaining seconds while leaving upgrades unlocked", () => {
  const needle = STARTERS.find(s => s.id === "needle")!;
  const draft: BuildRequest = { augments: {}, programs: [needle] };
  const plan = characterPlan(ctx.balance, draft, preview, [needle.id, null, null, null]);
  const ui = createSheetUiState();
  ui.expandedPrograms.add(needle.id);

  const lockedModel = characterModel(plan, { credits: 5000, canShop: true, sellLocks: { needle: 37 } }, false);
  const vm = buildSheetViewModel(lockedModel, slotKey, "B", ui, null, null);
  const slot = vm.programSlots[0];
  assert.equal(slot.kind, "equipped");
  assert.equal(slot.headerDown?.lock, "Locked for 37s after use");
  assert.equal(slot.headerUp?.lock, null, "upgrading a locked Program stays unlocked");
});
