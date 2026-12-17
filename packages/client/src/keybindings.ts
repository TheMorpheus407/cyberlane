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

/** Actions that act while the key is held, regardless of Shift (camera, panning, scoreboard). */
export const HELD_ACTIONS: ReadonlySet<Action> = new Set<Action>(["cameraCenter", "scoreboard", "panUp", "panDown", "panLeft", "panRight"]);

export const BINDINGS_STORAGE_KEY = "cyberlane.bindings.v1";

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

export class KeyMap {
  readonly bindings: Record<Action, KeyBinding>;
  private readonly lookup = new Map<string, Action>();
  private labels: Map<string, string> | null = null;

  constructor(overrides: Partial<Record<Action, KeyBinding>> = loadOverrides()) {
    this.bindings = { ...DEFAULT_BINDINGS, ...overrides } as Record<Action, KeyBinding>;
    this.index();
    void this.loadLayoutLabels();
  }

  private index(): void {
    this.lookup.clear();
    for (const [action, b] of Object.entries(this.bindings) as [Action, KeyBinding][]) {
      this.lookup.set(key(b.code, b.shift === true), action);
    }
  }

  /** Gives `action` a new key (see `rebound`) and stores the player's bindings. */
  rebind(action: Action, binding: KeyBinding): void {
    this.replace(rebound(this.bindings, action, binding));
  }

  resetToDefaults(): void {
    this.replace(DEFAULT_BINDINGS);
  }

  private replace(next: Readonly<Record<Action, KeyBinding>>): void {
    Object.assign(this.bindings, next);
    this.index();
    saveOverrides(overridesOf(this.bindings));
  }

  /** The action of a key event, or null. Held actions match with or without Shift. */
  actionOf(e: KeyboardEvent): Action | null {
    if (e.ctrlKey || e.altKey || e.metaKey) return null;
    const exact = this.lookup.get(key(e.code, e.shiftKey));
    if (exact) return exact;
    const plain = this.lookup.get(key(e.code, false));
    return plain && HELD_ACTIONS.has(plain) ? plain : null;
  }

  /** What the key is labelled on this player's keyboard (Chromium knows the layout), for help texts. */
  label(action: Action): string {
    return this.labelOf(this.bindings[action]);
  }

  labelOf(b: KeyBinding): string {
    const base = this.labels?.get(b.code)?.toUpperCase() ?? codeLabel(b.code);
    return b.shift ? `Shift+${base}` : base;
  }

  private async loadLayoutLabels(): Promise<void> {
    const kb = (navigator as unknown as { keyboard?: { getLayoutMap?: () => Promise<Map<string, string>> } }).keyboard;
    if (!kb?.getLayoutMap) return;
    try {
      this.labels = await kb.getLayoutMap();
    } catch {
      this.labels = null;
    }
  }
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

function saveOverrides(overrides: Partial<Record<Action, KeyBinding>>): void {
  try {
    localStorage.setItem(BINDINGS_STORAGE_KEY, JSON.stringify(overrides));
  } catch {
    // private mode: the bindings last for this page only
  }
}

function loadOverrides(): Partial<Record<Action, KeyBinding>> {
  try {
    const raw = localStorage.getItem(BINDINGS_STORAGE_KEY);
    if (!raw) return {};
    const parsed = JSON.parse(raw) as Record<string, KeyBinding>;
    const out: Partial<Record<Action, KeyBinding>> = {};
    for (const [action, b] of Object.entries(parsed)) {
      if (action in DEFAULT_BINDINGS && typeof b?.code === "string") out[action as Action] = { code: b.code, shift: b.shift === true };
    }
    return out;
  } catch {
    return {};
  }
}
