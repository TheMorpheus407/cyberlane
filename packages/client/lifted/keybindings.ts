// KeyBinding, Action, programDefaults, DEFAULT_BINDINGS, sameKey, bindable, assign, rebound, overridesOf, key, codeLabel (with ProgramSlot, ROW_1, ROW_2, PROGRAM_SLOTS) of packages/client/src/keybindings.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.

// Key bindings. Keys are named by their position on the keyboard (`KeyboardEvent.code`), so QWERTZ and QWERTY
// players press the same physical keys. Only plain keys and Shift: the browser takes Ctrl and Alt combinations
// for itself (Ctrl+W closes the tab), so events with Ctrl, Alt or Meta are ignored.
//
// The table is the single place to change the defaults; a player's own
// changes (settings, "Keys") are stored under BINDINGS_STORAGE_KEY and laid over the defaults.

export interface KeyBinding {
  /** KeyboardEvent.code, e.g. "KeyQ", "Digit1", "Space", "ArrowLeft". */
  code: string;
  shift?: boolean;
}

export type Action =
  | "attackMove"
  | "stop"
  | "shop"
  /** Reserved: Uplink (recall), arrives with the Program system. Does nothing until then. */
  | "uplink"
  /** Reserved: pause and resume all scripts (M4). */
  | "pauseScripts"
  | "scoreboard"
  /** Held: camera on the own Operative. */
  | "cameraCenter"
  | "cameraLock"
  | "panUp"
  | "panDown"
  | "panLeft"
  | "panRight"
  | "menu"
  /** Reserved: 24 Program slots, cast at the cursor (quick cast). */
  | ProgramSlot;

export type ProgramSlot = `program${number}`;

export const PROGRAM_SLOTS = 24;

const ROW_1 = ["KeyQ", "KeyW", "KeyE", "KeyR", "KeyD", "KeyF"];

const ROW_2 = ["Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6"];

function programDefaults(): Record<ProgramSlot, KeyBinding> {
  const out: Record<string, KeyBinding> = {};
  // Slots 1-6: Q W E R D F; 7-12: 1-6; 13-24: the same keys with Shift (second layer).
  ROW_1.forEach((code, i) => (out[`program${i + 1}`] = { code }));
  ROW_2.forEach((code, i) => (out[`program${i + 7}`] = { code }));
  ROW_1.forEach((code, i) => (out[`program${i + 13}`] = { code, shift: true }));
  ROW_2.forEach((code, i) => (out[`program${i + 19}`] = { code, shift: true }));
  return out as Record<ProgramSlot, KeyBinding>;
}

export const DEFAULT_BINDINGS: Record<Action, KeyBinding> = {
  attackMove: { code: "KeyA" },
  stop: { code: "KeyS" },
  shop: { code: "KeyP" },
  uplink: { code: "KeyB" },
  pauseScripts: { code: "KeyX" },
  scoreboard: { code: "Tab" },
  cameraCenter: { code: "Space" },
  cameraLock: { code: "KeyY" },
  panUp: { code: "ArrowUp" },
  panDown: { code: "ArrowDown" },
  panLeft: { code: "ArrowLeft" },
  panRight: { code: "ArrowRight" },
  menu: { code: "Escape" },
  ...programDefaults(),
};

function sameKey(a: KeyBinding, b: KeyBinding): boolean {
  return a.code === b.code && (a.shift === true) === (b.shift === true);
}

/** False for keys that cannot carry an action: modifiers alone, and F11, which the page keeps for fullscreen. */
export function bindable(code: string): boolean {
  return code !== "" && code !== "F11" && code !== "CapsLock" && !/^(Shift|Control|Alt|Meta|OS)(Left|Right)$/.test(code);
}

function assign(out: Record<Action, KeyBinding>, action: Action, binding: KeyBinding): void {
  const before = out[action];
  for (const other of Object.keys(out) as Action[]) {
    if (other !== action && sameKey(out[other], binding)) out[other] = before;
  }
  out[action] = binding;
}

/**
 * The bindings after `action` got `binding`. An action that held that key takes the key `action` had, so
 * nothing is ever left without a key. A Program slot of the first layer takes its twin of the second layer
 * along: the second layer is always the same key with Shift.
 */
export function rebound(bindings: Readonly<Record<Action, KeyBinding>>, action: Action, binding: KeyBinding): Record<Action, KeyBinding> {
  const out = { ...bindings };
  assign(out, action, binding.shift ? { code: binding.code, shift: true } : { code: binding.code });
  const slot = action.startsWith("program") ? Number(action.slice(7)) : 0;
  if (slot >= 1 && slot <= PROGRAM_SLOTS / 2 && !binding.shift) assign(out, `program${slot + PROGRAM_SLOTS / 2}`, { code: binding.code, shift: true });
  return out;
}

/** What differs from the defaults: the part of the bindings that is stored. */
export function overridesOf(bindings: Readonly<Record<Action, KeyBinding>>): Partial<Record<Action, KeyBinding>> {
  const out: Partial<Record<Action, KeyBinding>> = {};
  for (const action of Object.keys(DEFAULT_BINDINGS) as Action[]) {
    if (!sameKey(bindings[action], DEFAULT_BINDINGS[action])) out[action] = bindings[action];
  }
  return out;
}

function key(code: string, shift: boolean): string {
  return shift ? `S+${code}` : code;
}

function codeLabel(code: string): string {
  if (code.startsWith("Key")) return code.slice(3);
  if (code.startsWith("Digit")) return code.slice(5);
  if (code.startsWith("Arrow")) return code.slice(5);
  if (code === "Escape") return "Esc";
  return code;
}
