// The key list of the settings: which actions a player can rebind, what they are called, and which key a
// pressed key event stands for. Pure.
import { bindable, PROGRAM_SLOTS } from "../keybindings.ts";
import type { Action, KeyBinding } from "../keybindings.ts";

export interface KeyRow {
  action: Action;
  title: string;
}

const FIXED: readonly KeyRow[] = [
  { action: "attackMove", title: "Attack-move (then click)" },
  { action: "stop", title: "Stop" },
  { action: "shop", title: "Shop" },
  { action: "uplink", title: "Uplink to base" },
  { action: "scoreboard", title: "Scoreboard (hold)" },
  { action: "cameraCenter", title: "Camera on your Operative (hold)" },
  { action: "cameraLock", title: "Camera lock" },
  { action: "panUp", title: "Camera up" },
  { action: "panDown", title: "Camera down" },
  { action: "panLeft", title: "Camera left" },
  { action: "panRight", title: "Camera right" },
  { action: "pauseScripts", title: "Pause or resume your script" },
  { action: "menu", title: "Cancel / settings" },
];

/** The rows in display order. The second Program layer has no rows of its own: it is the same key with Shift. */
export function keyRows(): KeyRow[] {
  const programs: KeyRow[] = [];
  for (let slot = 1; slot <= PROGRAM_SLOTS / 2; slot++) programs.push({ action: `program${slot}`, title: `Program slot ${slot}` });
  return [...FIXED.slice(0, 2), ...programs, ...FIXED.slice(2)];
}

export interface KeyPress {
  code: string;
  shiftKey: boolean;
  ctrlKey: boolean;
  altKey: boolean;
  metaKey: boolean;
}

/**
 * The binding a pressed key gives `action` (null: an action of a script), or null if it cannot be bound (a
 * modifier alone, a combination the browser keeps). Program slots take the plain key: Shift is their second layer.
 */
export function bindingOf(action: Action | null, e: KeyPress): KeyBinding | null {
  if (e.ctrlKey || e.altKey || e.metaKey || !bindable(e.code)) return null;
  return e.shiftKey && !(action?.startsWith("program") ?? false) ? { code: e.code, shift: true } : { code: e.code };
}

/** What the key list calls a game action; a slot of the second Program layer is named by its first-layer twin. */
export function titleOf(action: Action): string {
  const slot = action.startsWith("program") ? Number(action.slice(7)) : 0;
  if (slot > PROGRAM_SLOTS / 2) return `Program slot ${slot - PROGRAM_SLOTS / 2} with Shift`;
  return keyRows().find((r) => r.action === action)?.title ?? action;
}
