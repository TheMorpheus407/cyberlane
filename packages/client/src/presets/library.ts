// The preset library as values: every change returns a new library. Pure.
import type { BuildPreset, PresetLibrary } from "@cyberlane/protocol";
import { PRESET_FORMAT, PRESET_LIMITS } from "@cyberlane/protocol";
import { migrateSteps } from "./entries.ts";

/**
 * A library in the format this build writes. One of an older format is migrated (entries.ts): `repeats` counts the
 * Program purchases that now wait for the player's word, `migrated` whether anything had to change.
 */
export function migrateLibrary(library: PresetLibrary): { library: PresetLibrary; migrated: boolean; repeats: number } {
  if (library.version >= PRESET_FORMAT) return { library, migrated: false, repeats: 0 };
  let repeats = 0;
  const presets = library.presets.map((p) => {
    const m = migrateSteps(p.steps);
    repeats += m.repeats;
    return { ...p, steps: m.steps };
  });
  return { library: { version: PRESET_FORMAT, presets, chosen: library.chosen }, migrated: true, repeats };
}

export function presetsFor(library: PresetLibrary, figure: string | null): BuildPreset[] {
  return library.presets.filter((p) => p.figure === null || p.figure === figure);
}

/** The preset in force for an Operative, or null. */
export function chosenFor(library: PresetLibrary, figure: string | null): BuildPreset | null {
  if (figure === null) return null;
  const id = library.chosen[figure];
  return presetsFor(library, figure).find((p) => p.id === id) ?? null;
}

function freeId(library: PresetLibrary, seed: number): string {
  let n = seed;
  while (library.presets.some((p) => p.id === `p${n.toString(36)}`)) n++;
  return `p${n.toString(36)}`;
}

function freeName(library: PresetLibrary, wanted: string): string {
  const taken = new Set(library.presets.map((p) => p.name));
  if (!taken.has(wanted)) return wanted;
  for (let n = 2; ; n++) {
    const suffix = ` ${n}`;
    const name = wanted.slice(0, PRESET_LIMITS.nameLength - suffix.length) + suffix;
    if (!taken.has(name)) return name;
  }
}

export function canAdd(library: PresetLibrary): boolean {
  return library.presets.length < PRESET_LIMITS.presets;
}

/** A new empty preset (not yet in the library). `seed` only has to differ between calls (a clock value). */
export function draftPreset(library: PresetLibrary, figure: string | null, seed: number): BuildPreset {
  return { id: freeId(library, seed), name: freeName(library, "Build order"), figure, steps: [] };
}

/**
 * A build order that came from outside (a file, the clipboard) as a new preset of this library, not yet in it:
 * an id of its own and a name no other preset has, so that it never replaces anything.
 */
export function adoptPreset(library: PresetLibrary, order: Pick<BuildPreset, "name" | "figure" | "steps">, seed: number): BuildPreset {
  return { id: freeId(library, seed), name: freeName(library, order.name), figure: order.figure, steps: order.steps.slice(0, PRESET_LIMITS.steps) };
}

/** Puts a preset into the library, replacing the one with its id. A choice it no longer fits is dropped. */
export function savePreset(library: PresetLibrary, preset: BuildPreset): PresetLibrary {
  const name = preset.name.trim().slice(0, PRESET_LIMITS.nameLength) || "Build order";
  const next = { ...preset, name, steps: preset.steps.slice(0, PRESET_LIMITS.steps) };
  const known = library.presets.some((p) => p.id === next.id);
  const presets = known ? library.presets.map((p) => (p.id === next.id ? next : p)) : [...library.presets, next];
  const chosen: Record<string, string> = {};
  for (const [figure, id] of Object.entries(library.chosen)) {
    if (id !== next.id || next.figure === null || next.figure === figure) chosen[figure] = id;
  }
  return { version: PRESET_FORMAT, presets, chosen };
}

export function deletePreset(library: PresetLibrary, id: string): PresetLibrary {
  const chosen: Record<string, string> = {};
  for (const [figure, chosenId] of Object.entries(library.chosen)) if (chosenId !== id) chosen[figure] = chosenId;
  return { version: PRESET_FORMAT, presets: library.presets.filter((p) => p.id !== id), chosen };
}

export function duplicatePreset(library: PresetLibrary, id: string, seed: number): PresetLibrary {
  const source = library.presets.find((p) => p.id === id);
  if (!source || !canAdd(library)) return library;
  const copy: BuildPreset = { ...source, id: freeId(library, seed), name: freeName(library, `${source.name} copy`.slice(0, PRESET_LIMITS.nameLength)), steps: source.steps.slice() };
  return { version: PRESET_FORMAT, presets: [...library.presets, copy], chosen: library.chosen };
}

/** Sets or clears (`id` null) the preset in force for an Operative. */
export function choosePreset(library: PresetLibrary, figure: string, id: string | null): PresetLibrary {
  const chosen = { ...library.chosen };
  if (id !== null && presetsFor(library, figure).some((p) => p.id === id)) chosen[figure] = id;
  else delete chosen[figure];
  return { version: PRESET_FORMAT, presets: library.presets, chosen };
}

/**
 * The account's library with the presets this browser made as a guest added (those whose id the account does not
 * hold yet, as far as the limit allows). The account's own entries and choices win.
 */
export function mergeLibraries(account: PresetLibrary, local: PresetLibrary): { library: PresetLibrary; added: number } {
  const presets = account.presets.slice();
  for (const p of local.presets) {
    if (presets.length >= PRESET_LIMITS.presets) break;
    if (!presets.some((x) => x.id === p.id)) presets.push(p);
  }
  const chosen = { ...local.chosen, ...account.chosen };
  for (const [figure, id] of Object.entries(chosen)) {
    const preset = presets.find((p) => p.id === id);
    if (!preset || (preset.figure !== null && preset.figure !== figure)) delete chosen[figure];
  }
  return { library: { version: PRESET_FORMAT, presets, chosen }, added: presets.length - account.presets.length };
}
