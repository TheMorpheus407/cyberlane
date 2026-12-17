// Build-order presets: what a player prepares in the menu and the client buys from in a match (auto-buy).
// A preset is an ordered list of shop catalogue step ids (docs/shop-catalogue.md, "Stable Step ID Grammar"); it
// carries no prices and no definitions, so it stays valid when numbers change, and every purchase made from it
// is an ordinary `commit` the server prices and checks. The library is stored in the browser for guests and with
// the account for signed-in players (account.ts: GET and POST /api/account/presets).
import { isFigure } from "./messages.ts";

export interface BuildPreset {
  /** Chosen by the client; unique within a library. */
  id: string;
  name: string;
  /** The Operative it was made for, or null for any. */
  figure: string | null;
  /** Catalogue step ids in purchase order. */
  steps: string[];
}

export interface PresetLibrary {
  /**
   * The entry format the library was written in. 1 (or no number): the build of 2026-11-23 afternoon, where a
   * Program purchase was `add:<entry>` and bought one more copy whenever it was replayed. 2: a Program purchase
   * names the instance it buys, `add:<entry>:<instance>`. A client migrates a library of an older format when it
   * loads it (client presets/entries.ts); the server stores what a client sends.
   */
  version: number;
  presets: BuildPreset[];
  /** The preset in force per Operative (figure id to preset id). An Operative without an entry plays without one. */
  chosen: Record<string, string>;
}

export const PRESET_LIMITS = { presets: 40, steps: 300, nameLength: 40, stepLength: 200, idLength: 32 } as const;

/** The entry format this build writes (see `PresetLibrary.version`). */
export const PRESET_FORMAT = 2;

const ID = /^[A-Za-z0-9_-]+$/;
// The step grammar's alphabet: ids, tree paths such as root.do[0].onHit[1], and block names.
const STEP = /^[A-Za-z0-9_.:\[\]+-]+$/;

export function emptyPresetLibrary(): PresetLibrary {
  return { version: PRESET_FORMAT, presets: [], chosen: {} };
}

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

/** True for a string with the shape of a catalogue step id (whether the shop knows it is another question). */
export function isPresetStep(step: unknown): step is string {
  return typeof step === "string" && step.length > 0 && step.length <= PRESET_LIMITS.stepLength && STEP.test(step);
}

/** A preset name as it is stored: without control characters, trimmed; "" if nothing is left or it is too long. */
export function presetName(name: unknown): string {
  if (typeof name !== "string") return "";
  const label = name.replace(/[\u0000-\u001f\u007f]/g, "").trim();
  return label.length > PRESET_LIMITS.nameLength ? "" : label;
}

function checkedPreset(raw: unknown): BuildPreset | null {
  if (!isRecord(raw)) return null;
  const { id, name, figure, steps } = raw;
  if (typeof id !== "string" || id.length > PRESET_LIMITS.idLength || !ID.test(id)) return null;
  const label = presetName(name);
  if (label.length === 0) return null;
  if (figure !== null && !isFigure(figure)) return null;
  if (!Array.isArray(steps) || steps.length > PRESET_LIMITS.steps) return null;
  const list: string[] = [];
  for (const step of steps) {
    if (!isPresetStep(step)) return null;
    list.push(step);
  }
  return { id, name: label, figure, steps: list };
}

/**
 * Untrusted data (a request body, localStorage) as a library, or null if anything in it is out of shape or over a
 * limit, or written in a format newer than this build knows. A library without a format number is of format 1.
 * Entries of `chosen` that name no preset, or a preset made for another Operative, are dropped.
 */
export function checkPresetLibrary(raw: unknown): PresetLibrary | null {
  if (!isRecord(raw) || !Array.isArray(raw.presets) || raw.presets.length > PRESET_LIMITS.presets) return null;
  const version = raw.version === undefined ? 1 : raw.version;
  if (typeof version !== "number" || !Number.isInteger(version) || version < 1 || version > PRESET_FORMAT) return null;
  const presets: BuildPreset[] = [];
  const ids = new Set<string>();
  for (const item of raw.presets) {
    const preset = checkedPreset(item);
    if (!preset || ids.has(preset.id)) return null;
    ids.add(preset.id);
    presets.push(preset);
  }
  const chosen: Record<string, string> = {};
  if (raw.chosen !== undefined) {
    if (!isRecord(raw.chosen)) return null;
    for (const [figure, id] of Object.entries(raw.chosen)) {
      if (!isFigure(figure) || typeof id !== "string") return null;
      const preset = presets.find((p) => p.id === id);
      if (preset && (preset.figure === null || preset.figure === figure)) chosen[figure] = id;
    }
  }
  return { version, presets, chosen };
}
