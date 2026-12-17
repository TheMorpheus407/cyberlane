// A build order as a file or a piece of text that players pass on. Pure: text in, a checked order or a message
// out. The text is untrusted (somebody else wrote it), so it is read strictly and nothing of it is ever used as
// markup; the entries are the shop's catalogue step ids and are only ever looked up in the shop.
//
//   {
//     "format": "cyberlane-build-order",
//     "version": 2,
//     "name": "Smoke carry",
//     "figure": null,                       (or the id of the Operative it was made for)
//     "entries": ["stat:weapon:up", "add:needle:needle", …]
//   }
//
// Version 1 (the build of 2026-11-23) wrote a Program purchase as "add:needle"; such a file is migrated like a
// stored library (entries.ts): a repeated purchase of the same Program waits for the player's word.
import type { BuildPreset } from "@cyberlane/protocol";
import { isFigure, isPresetStep, presetName, PRESET_LIMITS } from "@cyberlane/protocol";
import { migrateSteps, type StepFinder } from "./entries.ts";
import { replayOrder } from "./orderModel.ts";

export const SHARE_FORMAT = "cyberlane-build-order";
export const SHARE_VERSION = 2;
/** Larger texts are refused unread: 300 entries of the longest id stay far below this. */
export const SHARE_MAX_CHARS = 96 * 1024;
export const SHARE_EXTENSION = ".build-order.json";

/** What a shared text holds: a build order without an id of its own (the library gives it one). */
export interface SharedOrder {
  name: string;
  figure: string | null;
  steps: string[];
}

export type ReadResult = { ok: true; order: SharedOrder; notes: string[] } | { ok: false; message: string };

export function writeShared(preset: Pick<BuildPreset, "name" | "figure" | "steps">): string {
  return `${JSON.stringify({ format: SHARE_FORMAT, version: SHARE_VERSION, name: preset.name, figure: preset.figure, entries: preset.steps }, null, 2)}\n`;
}

/** A file name from the order's name: lower case, words joined by hyphens. */
export function sharedFileName(name: string): string {
  const base = name.toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-+|-+$/g, "");
  return `${base || "build-order"}${SHARE_EXTENSION}`;
}

const NOT_ONE = "This is not a build-order file";

function fail(message: string): ReadResult {
  return { ok: false, message };
}

/**
 * Reads a shared text as far as its shape goes. Refused: anything that is not this format, a newer version, more
 * entries than a build order holds, an entry that is not a step id. Mended with a note: a missing or unusable
 * name, an Operative this game does not know (the order then fits any).
 */
export function readShared(text: string): ReadResult {
  if (text.length > SHARE_MAX_CHARS) return fail(`${NOT_ONE}: it is too large (a build order has at most ${PRESET_LIMITS.steps} entries).`);
  let raw: unknown;
  try {
    raw = JSON.parse(text.replace(/^﻿/, ""));
  } catch {
    return fail(`${NOT_ONE}: the text is not JSON.`);
  }
  if (typeof raw !== "object" || raw === null || Array.isArray(raw)) return fail(`${NOT_ONE}.`);
  const { format, version, name, figure, entries } = raw as Record<string, unknown>;
  if (format !== SHARE_FORMAT) return fail(`${NOT_ONE}: it lacks the mark "${SHARE_FORMAT}".`);
  if (typeof version !== "number" || !Number.isInteger(version) || version < 1) return fail(`${NOT_ONE}: it names no version.`);
  if (version > SHARE_VERSION) return fail(`This build order was written by a newer version of the game (format ${version}; this game reads up to ${SHARE_VERSION}). Update the game to import it.`);
  if (!Array.isArray(entries)) return fail(`${NOT_ONE}: it has no list of entries.`);
  if (entries.length > PRESET_LIMITS.steps) return fail(`This build order has ${entries.length} entries; a build order holds at most ${PRESET_LIMITS.steps}.`);
  const bad = entries.findIndex((entry) => !isPresetStep(entry));
  if (bad >= 0) return fail(`Entry ${bad + 1} of this build order is not a shop step. Nothing was imported.`);
  const notes: string[] = [];
  let label = presetName(name);
  if (label === "") {
    label = "Imported build order";
    notes.push("It had no usable name and was given one.");
  }
  let made: string | null = null;
  if (isFigure(figure)) made = figure;
  else if (figure !== null && figure !== undefined) notes.push("It was made for an Operative this game does not know and now fits any Operative.");
  let steps = entries as string[];
  if (version < SHARE_VERSION) {
    const m = migrateSteps(steps);
    steps = m.steps;
    if (m.repeats > 0) notes.push(`It comes from an older game: ${m.repeats === 1 ? "1 repeated Program purchase waits" : `${m.repeats} repeated Program purchases wait`} for your word in the editor (a second copy, or remove it).`);
  }
  return { ok: true, order: { name: label, figure: made, steps }, notes };
}

/** How many unknown entries a message names before it only counts. */
const NAMED = 4;

/**
 * Reads a shared text and looks every entry up in the shop. Entries the shop does not know (or no longer offers
 * at that point of the order) are left out and named; what was bought for them goes with them. An order of which
 * nothing is left is refused.
 */
export function importShared(finder: StepFinder, text: string): ReadResult {
  const read = readShared(text);
  if (!read.ok) return read;
  // Entries the shop does not take are left out, and with them what depended on them; a repeat waiting for the
  // player's word stays (it is shown and never bought until confirmed).
  let steps = read.order.steps;
  const unknown: string[] = [];
  for (;;) {
    const order = replayOrder(finder, steps);
    const out = new Set(order.entries.flatMap((e, i) => (e.problem !== null && !e.waiting ? [i] : [])));
    if (out.size === 0) break;
    for (const i of out) unknown.push(steps[i]);
    steps = steps.filter((_, i) => !out.has(i));
  }
  if (unknown.length === 0) return { ...read, order: { ...read.order, steps } };
  if (steps.length === 0) return fail(`None of the ${unknown.length} entries of this build order exists in this game's shop (the first: ${unknown[0]}). Nothing was imported.`);
  const named = unknown.slice(0, NAMED).join(", ");
  const more = unknown.length > NAMED ? ` and ${unknown.length - NAMED} more` : "";
  const count = unknown.length === 1 ? "1 entry is" : `${unknown.length} entries are`;
  return { ok: true, order: { ...read.order, steps }, notes: [...read.notes, `${count} not in this game's shop and ${unknown.length === 1 ? "was" : "were"} left out: ${named}${more}.`] };
}
