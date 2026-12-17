// The keys of a script package's actions (manifest "keys"): the package's defaults with the player's own choice
// laid over them, kept per package name in the browser. In a match with that package its keys are looked up
// before the game's own bindings (input.ts), so a key that both name belongs to the script in that match; the
// key list says so next to the row. Pure apart from the store handed in.
import type { KeyAction } from "@cyberlane/script-host";
import { bindable } from "../keybindings.ts";
import type { Action, KeyBinding } from "../keybindings.ts";
import type { KeyValueStore } from "./library.ts";

export const SCRIPT_KEYS_STORAGE_KEY = "cyberlane.scriptKeys.v1";

/** Package name to action id to the player's binding; only what differs from the package's default is kept. */
type Stored = Record<string, Record<string, KeyBinding>>;

export interface ScriptKeyRow {
  id: string;
  title: string;
  binding: KeyBinding;
}

function same(a: KeyBinding, b: KeyBinding): boolean {
  return a.code === b.code && (a.shift === true) === (b.shift === true);
}

export class ScriptKeys {
  readonly packageName: string;
  private readonly actions: readonly KeyAction[];
  private readonly store: KeyValueStore;
  private readonly bindings = new Map<string, KeyBinding>();

  constructor(packageName: string, actions: readonly KeyAction[] | undefined, store: KeyValueStore) {
    this.packageName = packageName;
    this.actions = actions ?? [];
    this.store = store;
    const own = this.read()[packageName] ?? {};
    for (const a of this.actions) {
      const b = own[a.id];
      this.bindings.set(a.id, b && typeof b.code === "string" ? { code: b.code, shift: b.shift === true } : { code: a.key });
    }
  }

  get empty(): boolean {
    return this.actions.length === 0;
  }

  rows(): ScriptKeyRow[] {
    return this.actions.map((a) => ({ id: a.id, title: a.title ?? a.id, binding: this.bindings.get(a.id) ?? { code: a.key } }));
  }

  /** The action a pressed key stands for, or null. Escape and keys nothing may carry always stay the game's. */
  actionOf(code: string, shift: boolean): string | null {
    if (code === "Escape" || !bindable(code)) return null;
    for (const [id, b] of this.bindings) if (same(b, { code, shift })) return id;
    return null;
  }

  /** The code of an action's key (for releasing it after Shift changed), or null. */
  codeOf(id: string): string | null {
    return this.bindings.get(id)?.code ?? null;
  }

  /** Gives an action a new key. Another action of the package that had that key takes this one's old key. */
  rebind(id: string, binding: KeyBinding): void {
    const before = this.bindings.get(id);
    if (!before) return;
    const next = binding.shift ? { code: binding.code, shift: true } : { code: binding.code };
    for (const [other, b] of this.bindings) if (other !== id && same(b, next)) this.bindings.set(other, before);
    this.bindings.set(id, next);
    this.save();
  }

  reset(): void {
    for (const a of this.actions) this.bindings.set(a.id, { code: a.key });
    this.save();
  }

  private read(): Stored {
    try {
      const parsed = JSON.parse(this.store.getItem(SCRIPT_KEYS_STORAGE_KEY) ?? "{}") as unknown;
      return typeof parsed === "object" && parsed !== null && !Array.isArray(parsed) ? (parsed as Stored) : {};
    } catch {
      return {};
    }
  }

  private save(): void {
    const all = this.read();
    const own: Record<string, KeyBinding> = {};
    for (const a of this.actions) {
      const b = this.bindings.get(a.id);
      if (b && !same(b, { code: a.key })) own[a.id] = b;
    }
    if (Object.keys(own).length > 0) all[this.packageName] = own;
    else delete all[this.packageName];
    try {
      this.store.setItem(SCRIPT_KEYS_STORAGE_KEY, JSON.stringify(all));
    } catch {
      // Private mode or full storage: the choice lasts for this page.
    }
  }
}

/** The game's own action on the same key, which the script's key comes before in a match with the script. */
export function shadowedAction(game: Readonly<Record<Action, KeyBinding>>, binding: KeyBinding): Action | null {
  for (const action of Object.keys(game) as Action[]) if (same(game[action], binding)) return action;
  return null;
}
