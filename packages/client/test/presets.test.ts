// Build-order presets: the library as values, the order being edited, and what the menu tile shows.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { PresetLibrary } from "@cyberlane/protocol";
import { checkPresetLibrary, PRESET_FORMAT, PRESET_LIMITS } from "@cyberlane/protocol";
import { createPreview } from "@cyberlane/sim";
import { scene } from "../../sim/test/helpers.ts";
import { choosePreset, chosenFor, deletePreset, draftPreset, duplicatePreset, mergeLibraries, presetsFor, savePreset } from "../src/presets/library.ts";
import { presetMenuModel } from "../src/presets/menuModel.ts";
import { removeEntry, replayOrder, stepIdOf, takeBack } from "../src/presets/orderModel.ts";

const { ctx } = scene();
const preview = createPreview(ctx.balance, ctx.pricingData, ctx.windowTicks, ctx.teamSize);
const EMPTY: PresetLibrary = { version: PRESET_FORMAT, presets: [], chosen: {} };
const label = (figure: string): string => figure.toUpperCase();

function library(): PresetLibrary {
  let lib = savePreset(EMPTY, { ...draftPreset(EMPTY, null, 1), name: "Carry", steps: ["stat:weapon:up"] });
  lib = savePreset(lib, { ...draftPreset(lib, "lux", 1), name: "Lux burst", steps: ["add:needle", "stat:compute:up"] });
  return lib;
}

test("library: saved, renamed, duplicated and deleted presets stay a library the server accepts", () => {
  let lib = library();
  assert.deepEqual(lib.presets.map((p) => [p.name, p.figure]), [["Carry", null], ["Lux burst", "lux"]]);
  assert.notEqual(lib.presets[0].id, lib.presets[1].id);
  lib = savePreset(lib, { ...lib.presets[0], name: `  ${"x".repeat(60)}  ` });
  assert.equal(lib.presets[0].name.length, PRESET_LIMITS.nameLength);
  lib = savePreset(lib, { ...lib.presets[0], name: "  " });
  assert.equal(lib.presets[0].name, "Build order", "an empty name falls back to the default");
  lib = duplicatePreset(lib, lib.presets[1].id, 1);
  assert.deepEqual(lib.presets.map((p) => p.name), ["Build order", "Lux burst", "Lux burst copy"]);
  assert.deepEqual(lib.presets[2].steps, lib.presets[1].steps);
  assert.equal(new Set(lib.presets.map((p) => p.id)).size, 3);
  assert.deepEqual(checkPresetLibrary(JSON.parse(JSON.stringify(lib))), lib);
  lib = deletePreset(lib, lib.presets[1].id);
  assert.deepEqual(lib.presets.map((p) => p.name), ["Build order", "Lux burst copy"]);
});

test("library: one preset is in force per Operative, and only one that fits it", () => {
  let lib = library();
  const [carry, lux] = lib.presets;
  assert.deepEqual(presetsFor(lib, "sudo").map((p) => p.name), ["Carry"]);
  assert.deepEqual(presetsFor(lib, "lux").map((p) => p.name), ["Carry", "Lux burst"]);
  assert.equal(chosenFor(lib, "lux"), null);
  lib = choosePreset(lib, "lux", lux.id);
  lib = choosePreset(lib, "sudo", lux.id);
  lib = choosePreset(lib, "hush", carry.id);
  assert.deepEqual(lib.chosen, { lux: lux.id, hush: carry.id }, "a preset made for another Operative cannot be chosen");
  assert.equal(chosenFor(lib, "lux")?.name, "Lux burst");
  assert.equal(chosenFor(lib, null), null);
  // Making the chosen preset another Operative's, or deleting it, ends the choice.
  assert.deepEqual(savePreset(lib, { ...carry, figure: "sudo" }).chosen, { lux: lux.id });
  assert.deepEqual(deletePreset(lib, lux.id).chosen, { hush: carry.id });
  assert.deepEqual(choosePreset(lib, "lux", null).chosen, { hush: carry.id });
});

test("library: at sign-in the account's presets win and the guest's own are added", () => {
  const account = library();
  const guest = savePreset(savePreset(EMPTY, { id: account.presets[0].id, name: "Clash", figure: null, steps: [] }), { id: "guest1", name: "Guest made", figure: null, steps: ["stat:weapon:up"] });
  const merged = mergeLibraries(choosePreset(account, "lux", account.presets[1].id), choosePreset(choosePreset(guest, "lux", "guest1"), "sudo", "guest1"));
  assert.deepEqual(merged.library.presets.map((p) => p.name), ["Carry", "Lux burst", "Guest made"]);
  assert.equal(merged.added, 1);
  assert.deepEqual(merged.library.chosen, { lux: account.presets[1].id, sudo: "guest1" });
  assert.equal(mergeLibraries(account, EMPTY).added, 0);
});

test("order: the list replays from the empty build with running costs; entries that do not fit stay, marked", () => {
  const order = replayOrder(preview, ["stat:weapon:up", "add:needle", "stat:weapon:up", "stat:gone:up", "stat:integrity:down"]);
  assert.deepEqual(order.steps, ["stat:weapon:up", "add:needle", "stat:weapon:up", "stat:gone:up", "stat:integrity:down"]);
  assert.equal(order.problems, 2);
  assert.deepEqual(order.entries.map((e) => e.problem !== null), [false, false, false, true, true]);
  assert.equal(order.build.augments.weapon, 2);
  assert.deepEqual(order.entries.map((e) => e.adds), [null, "needle", null, null, null]);
  assert.equal(order.entries[2].total, order.entries.reduce((sum, e) => sum + e.cost, 0));
  assert.equal(order.entries[2].total, preview.price(order.build) - preview.price({ augments: {}, programs: [] }));
  assert.equal(stepIdOf({ id: "needle", kind: "programAdd" }), "add:needle");
  assert.equal(stepIdOf({ id: "stat:weapon:up", kind: "stat" }), "stat:weapon:up");
});

test("order: taking back removes the entry and what depended on it", () => {
  const withNeedle = replayOrder(preview, ["add:needle"]);
  const up = preview.programCatalogue(withNeedle.build, "needle")?.steps.find((s) => s.direction === "up" && s.kind === "param");
  assert.ok(up);
  const order = replayOrder(preview, ["stat:weapon:up", "add:needle", up.id, "stat:weapon:up", up.id]);
  assert.equal(order.steps.length, 5);
  // A stat's minus takes the last such step out.
  assert.deepEqual(takeBack(preview, order, "stat:weapon:down")?.steps, ["stat:weapon:up", "add:needle", up.id, up.id]);
  // Removing the Program takes its purchase and its upgrades out.
  assert.deepEqual(takeBack(preview, order, "remove:needle")?.steps, ["stat:weapon:up", "stat:weapon:up"]);
  // Removing the purchase entry from the list drops the upgrades that no longer resolve.
  assert.deepEqual(removeEntry(preview, order, 1).steps, ["stat:weapon:up", "stat:weapon:up"]);
  assert.equal(takeBack(preview, order, "stat:integrity:down"), null, "nothing of that kind was bought");
  assert.equal(takeBack(preview, order, "remove:ghost"), null);
});

test("menu: the tile names the preset in force for the picked Operative and offers the fitting ones", () => {
  const lib = library();
  const off = presetMenuModel(lib, "lux", label, "local");
  assert.equal(off.note, "LUX: auto-buy off");
  assert.deepEqual(off.choice?.options.map((o) => o.label), ["Off: buy by hand", "Carry", "Lux burst"]);
  assert.equal(off.choice?.selected, "");
  assert.match(off.storage, /this browser/);
  const on = presetMenuModel(choosePreset(lib, "lux", lib.presets[1].id), "lux", label, "account");
  assert.equal(on.note, "LUX: Lux burst");
  assert.deepEqual(on.rows.map((r) => [r.name, r.scope, r.entries, r.active]), [["Carry", "Any Operative", "1 entry", false], ["Lux burst", "LUX", "2 entries", true]]);
  assert.match(on.storage, /account/);
  assert.equal(presetMenuModel(lib, null, label, "local").choice, null);
  assert.equal(presetMenuModel(EMPTY, "lux", label, "local").note, "Plan purchases, buy automatically");
  let full = EMPTY;
  for (let i = 0; i < PRESET_LIMITS.presets; i++) full = savePreset(full, draftPreset(full, null, i));
  assert.equal(presetMenuModel(full, "lux", label, "local").canAdd, false);
});
