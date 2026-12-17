// Pure hold-to-repeat scheduler for shop plus/minus controls.
// Fires once immediately on press, waits for the initial hold delay, then repeats on an interval
// while waiting for any in-flight server transaction to settle before triggering the next step.

export interface HoldTimers {
  setTimeout(fn: () => void, ms: number): number;
  clearTimeout(id: number): void;
  setInterval(fn: () => void, ms: number): number;
  clearInterval(id: number): void;
}

export interface HoldAction {
  rowKey: string;
  direction: "up" | "down";
  isPending(): boolean;
  canFire(): boolean;
  fire(): void;
}

export const HOLD_DELAY_MS = 380;
export const HOLD_INTERVAL_MS = 140;

const defaultTimers: HoldTimers = {
  setTimeout: (fn, ms) => globalThis.setTimeout(fn, ms) as unknown as number,
  clearTimeout: id => globalThis.clearTimeout(id),
  setInterval: (fn, ms) => globalThis.setInterval(fn, ms) as unknown as number,
  clearInterval: id => globalThis.clearInterval(id),
};

export class HoldRepeater {
  private readonly timers: HoldTimers;
  private delayId: number | null = null;
  private repeatId: number | null = null;
  private active: HoldAction | null = null;
  private repeating = false;

  constructor(timers: HoldTimers = defaultTimers) {
    this.timers = timers;
  }

  get current(): { rowKey: string; direction: "up" | "down" } | null {
    return this.active ? { rowKey: this.active.rowKey, direction: this.active.direction } : null;
  }

  start(action: HoldAction): void {
    this.stop();
    if (!action.canFire()) return;
    this.active = action;
    this.repeating = false;
    action.fire();
    this.delayId = this.timers.setTimeout(() => {
      this.delayId = null;
      if (!this.active) return;
      this.repeating = true;
      this.step();
      if (!this.active) return;
      this.repeatId = this.timers.setInterval(() => this.step(), HOLD_INTERVAL_MS);
    }, HOLD_DELAY_MS);
  }

  /** Called when a server transaction confirms so a held button responds promptly without queuing. */
  notifySettled(): void {
    if (this.repeating && this.active && !this.active.isPending()) this.step();
  }

  private step(): void {
    const cur = this.active;
    if (!cur) return;
    // Wait for the active quote/commit round trip instead of cancelling the hold.
    if (cur.isPending()) return;
    if (!cur.canFire()) {
      this.stop();
      return;
    }
    cur.fire();
  }

  stop(): void {
    if (this.delayId !== null) {
      this.timers.clearTimeout(this.delayId);
      this.delayId = null;
    }
    if (this.repeatId !== null) {
      this.timers.clearInterval(this.repeatId);
      this.repeatId = null;
    }
    this.active = null;
    this.repeating = false;
  }
}
