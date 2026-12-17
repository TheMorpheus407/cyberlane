import { type ProgramDef } from "@cyberlane/sim";

/** Edits of the same field within this time count as one step (a slider drag, typing a number). */
const MERGE_MS = 800;
const HISTORY_LIMIT = 100;

/**
 * Undo and redo for the editor: snapshots of the whole definition after each edit. Edits of one field in quick
 * succession merge into one step, so that a slider drag is undone at once.
 */
export class EditHistory {
  private past: string[] = [];
  private future: string[] = [];
  private current: string;
  private lastKey: string | null = null;
  private lastAt = -Infinity;

  constructor(def: ProgramDef) {
    this.current = JSON.stringify(def);
  }

  /** Starts over with `def` (a Program was opened). */
  reset(def: ProgramDef): void {
    this.past = [];
    this.future = [];
    this.current = JSON.stringify(def);
    this.lastKey = null;
  }

  /** The definition after an edit; `key` names the field (null for structural edits, which never merge). */
  record(def: ProgramDef, key: string | null, nowMs: number): void {
    const text = JSON.stringify(def);
    if (text === this.current) return;
    const merge = key !== null && key === this.lastKey && nowMs - this.lastAt < MERGE_MS && this.past.length > 0;
    if (!merge) {
      this.past.push(this.current);
      if (this.past.length > HISTORY_LIMIT) this.past.shift();
    }
    this.current = text;
    this.future = [];
    this.lastKey = key;
    this.lastAt = nowMs;
  }

  get canUndo(): boolean {
    return this.past.length > 0;
  }

  get canRedo(): boolean {
    return this.future.length > 0;
  }

  /** The definition before the last step, or null. */
  undo(): ProgramDef | null {
    const prev = this.past.pop();
    if (prev === undefined) return null;
    this.future.push(this.current);
    this.current = prev;
    this.lastKey = null;
    return JSON.parse(prev) as ProgramDef;
  }

  redo(): ProgramDef | null {
    const next = this.future.pop();
    if (next === undefined) return null;
    this.past.push(this.current);
    this.current = next;
    this.lastKey = null;
    return JSON.parse(next) as ProgramDef;
  }
}
