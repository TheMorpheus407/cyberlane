// Build orders as files and text: what is written, what is read back, and what is refused with which words.
import assert from "node:assert/strict";
import { test } from "node:test";
import { checkPresetLibrary, PRESET_FORMAT, PRESET_LIMITS } from "@cyberlane/protocol";
import type { PresetLibrary } from "@cyberlane/protocol";
import { createPreview } from "@cyberlane/sim";
import { scene } from "../../sim/test/helpers.ts";
import { adoptPreset, savePreset } from "../src/presets/library.ts";
import { importShared, readShared, SHARE_FORMAT, SHARE_MAX_CHARS, SHARE_VERSION, sharedFileName, writeShared } from "../src/presets/share.ts";

const { ctx } = scene();
const preview = createPreview(ctx.balance, ctx.pricingData, ctx.windowTicks, ctx.teamSize);
const CARRY = { name: "Smoke carry", figure: "sudo", steps: ["stat:weapon:up", "add:needle", "stat:fireRate:up"] };
const text = (over: Record<string, unknown>): string => JSON.stringify({ format: SHARE_FORMAT, version: SHARE_VERSION, name: "X", figure: null, entries: ["stat:weapon:up"], ...over });
const refusal = (raw: string): string => {
  const r = importShared(preview, raw);
  assert.equal(r.ok, false, "refused");
  return r.ok ? "" : r.message;
};

test("share: a build order is written as small readable JSON and read back as it was", () => {
  const written = writeShared(CARRY);
  assert.deepEqual(JSON.parse(written), { format: "cyberlane-build-order", version: 2, name: "Smoke carry", figure: "sudo", entries: CARRY.steps });
  assert.ok(written.includes("\n  \"entries\": [\n"), "one entry per line");
  assert.deepEqual(importShared(preview, written), { ok: true, order: CARRY, notes: [] });
  assert.deepEqual(importShared(preview, `﻿${written}`), { ok: true, order: CARRY, notes: [] }, "a byte order mark does not matter");
  assert.equal(sharedFileName("Smoke carry"), "smoke-carry.build-order.json");
  assert.equal(sharedFileName("  ¿¡ "), "build-order.build-order.json");
});

test("share: what is no build-order file is refused, and the message says why", () => {
  assert.match(refusal("hello"), /not a build-order file: the text is not JSON/);
  assert.match(refusal("[1,2]"), /not a build-order file/);
  assert.match(refusal(JSON.stringify({ entries: ["stat:weapon:up"] })), /lacks the mark "cyberlane-build-order"/);
  assert.match(refusal(text({ version: "1" })), /names no version/);
  assert.match(refusal(text({ version: 3 })), /newer version of the game \(format 3; this game reads up to 2\)/);
  assert.match(refusal(text({ entries: "stat:weapon:up" })), /no list of entries/);
  assert.match(refusal(text({ entries: new Array(PRESET_LIMITS.steps + 1).fill("stat:weapon:up") })), /has 301 entries; a build order holds at most 300/);
  assert.match(refusal(text({ entries: ["stat:weapon:up", "<img src=x onerror=alert(1)>"] })), /Entry 2 of this build order is not a shop step/);
  assert.match(refusal(text({ entries: ["stat:weapon:up", 7] })), /Entry 2/);
  assert.match(refusal("x".repeat(SHARE_MAX_CHARS + 1)), /too large/);
  assert.match(refusal(text({ entries: ["stat:nothing:up", "add:ghost"] })), /None of the 2 entries .* \(the first: stat:nothing:up\)/);
});

test("share: entries this game's shop does not know are left out, counted and named; the rest is imported", () => {
  const read = importShared(preview, text({ name: "Mixed", entries: ["stat:weapon:up", "stat:nothing:up", "add:needle", "add:ghost", "prog:ghost:proc:up", "a:b", "c:d", "e:f", "stat:weapon:up"] }));
  assert.ok(read.ok);
  assert.deepEqual(read.order.steps, ["stat:weapon:up", "add:needle", "stat:weapon:up"]);
  assert.deepEqual(read.notes, ["6 entries are not in this game's shop and were left out: stat:nothing:up, add:ghost, prog:ghost:proc:up, a:b and 2 more."]);
  const one = importShared(preview, text({ entries: ["stat:weapon:up", "stat:nothing:up"] }));
  assert.ok(one.ok);
  assert.deepEqual(one.notes, ["1 entry is not in this game's shop and was left out: stat:nothing:up."]);
});

test("share: a missing name and an unknown Operative are mended with a note", () => {
  const read = readShared(text({ name: "  \u0007 ", figure: "nobody" }));
  assert.ok(read.ok);
  assert.equal(read.order.name, "Imported build order");
  assert.equal(read.order.figure, null);
  assert.equal(read.notes.length, 2);
  const long = readShared(text({ name: "n".repeat(PRESET_LIMITS.nameLength + 1) }));
  assert.ok(long.ok && long.order.name === "Imported build order");
});

test("share: an imported build order is a new copy with an id and a name of its own", () => {
  const empty: PresetLibrary = { version: PRESET_FORMAT, presets: [], chosen: {} };
  const first = adoptPreset(empty, CARRY, 5);
  const lib = savePreset(empty, first);
  const again = adoptPreset(lib, CARRY, 5);
  assert.notEqual(again.id, first.id);
  assert.equal(again.name, "Smoke carry 2");
  const both = savePreset(lib, again);
  assert.equal(both.presets.length, 2, "nothing was replaced");
  assert.deepEqual(checkPresetLibrary(JSON.parse(JSON.stringify(both))), both, "the library with the import is one the server accepts");
  const round = importShared(preview, writeShared(both.presets[1]));
  assert.ok(round.ok);
  assert.deepEqual(round.order.steps, CARRY.steps);
});

test("share: a file of format 1 (the build of 2026-11-23) is migrated; a repeated Program purchase waits, an unknown one is left out", () => {
  const read = importShared(preview, text({ version: 1, entries: ["add:needle", "stat:weapon:up", "add:needle", "add:ghost"] }));
  assert.ok(read.ok);
  assert.deepEqual(read.order.steps, ["add:needle:needle", "stat:weapon:up", "add:needle"], "the repeat stays, marked, for the player's word");
  assert.match(read.notes.join(" "), /older game: 1 repeated Program purchase waits for your word/);
  assert.match(read.notes.join(" "), /1 entry is not in this game's shop and was left out: add:ghost:ghost\./);
});
