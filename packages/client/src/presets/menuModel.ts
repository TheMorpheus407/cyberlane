// What the menu's build-order tile shows. Pure.
import type { PresetLibrary } from "@cyberlane/protocol";
import { problemNote, type OrderProblem } from "./entries.ts";
import { canAdd, chosenFor, presetsFor } from "./library.ts";
import type { SyncState } from "./storage.ts";

export interface PresetRow {
  id: string;
  name: string;
  /** "Any Operative" or the Operative's name. */
  scope: string;
  entries: string;
  /** In force for the Operative picked right now. */
  active: boolean;
  /** What of the order does not fit this game's shop (entries.ts); "" when everything does or it is not checked yet. */
  warning: string;
}

export interface PresetMenuModel {
  /** The tile's one-line summary. */
  note: string;
  /** The choice for the picked Operative: "" is playing without a build order. */
  choice: { label: string; options: { value: string; label: string }[]; selected: string } | null;
  rows: PresetRow[];
  canAdd: boolean;
  storage: string;
}

const STORAGE: Record<SyncState, string> = {
  local: "Stored in this browser. Sign in to keep them with your account.",
  account: "Stored with your account.",
  unsaved: "Not saved to your account yet (the server did not answer); kept in this browser.",
};

/**
 * `check`: the order checked against the shop (entries.ts); null until the shop's catalogue is loaded, then every
 * row says what of its order does not fit, before a match uses it.
 */
export function presetMenuModel(library: PresetLibrary, figure: string | null, label: (figure: string) => string, state: SyncState, check: ((steps: readonly string[]) => OrderProblem[]) | null = null): PresetMenuModel {
  const chosen = chosenFor(library, figure);
  const rows = library.presets.map((p): PresetRow => ({
    id: p.id,
    name: p.name,
    scope: p.figure === null ? "Any Operative" : label(p.figure),
    entries: p.steps.length === 1 ? "1 entry" : `${p.steps.length} entries`,
    active: chosen?.id === p.id,
    warning: check ? problemNote(check(p.steps)) : "",
  }));
  const choice = figure === null ? null : {
    label: `Auto-buy for ${label(figure)}`,
    options: [{ value: "", label: "Off: buy by hand" }, ...presetsFor(library, figure).map((p) => ({ value: p.id, label: p.name }))],
    selected: chosen?.id ?? "",
  };
  const note = figure === null
    ? `${library.presets.length} saved`
    : chosen ? `${label(figure)}: ${chosen.name}` : library.presets.length > 0 ? `${label(figure)}: auto-buy off` : "Plan purchases, buy automatically";
  return { note, choice, rows, canAdd: canAdd(library), storage: STORAGE[state] };
}
