// The core takes one action per player and window (attack, cast or cancel), the latest one; earlier actions of the
// same window are dropped without a word (packages/sim/src/systems/commands.ts). A cast followed by a quick right
// click on an enemy, or two quick casts, would lose the cast. The gate keeps the player's actions apart on the wire:
// while an own cast still waits for its window boundary (not acknowledged yet, or acknowledged for a boundary the
// server clock has not reached), a further action is held by the game and sent once the boundary has passed. The
// acknowledgements say which window each action went into; an action that a later one replaced in the same window
// is reported, so that the game can take back its prediction or send it again.
//
// Pure, so that it runs in Node tests.

export type ActionKind = "cast" | "attack";

interface SentAction {
  n: number;
  kind: ActionKind;
  /** Estimated server tick when it was sent. */
  sentAt: number;
  window: number | null;
  /** Tick at which the core applies it, from the acknowledgement. */
  applies: number | null;
}

/** An acknowledgement that has not come after this many ticks no longer holds anything back. */
const ACK_TIMEOUT_TICKS = 30;

export class ActionGate {
  private readonly windowTicks: number;
  private readonly sent: SentAction[] = [];

  constructor(windowTicks: number) {
    this.windowTicks = windowTicks;
  }

  /** True while an own cast waits for its window boundary: a further action now would replace it. */
  castOpen(est: number): boolean {
    for (const s of this.sent) {
      if (s.kind !== "cast") continue;
      if (s.applies === null ? est - s.sentAt < ACK_TIMEOUT_TICKS : est < s.applies) return true;
    }
    return false;
  }

  /** An action command went out. */
  note(n: number, kind: ActionKind, est: number): void {
    this.sent.push({ n, kind, sentAt: est, window: null, applies: null });
    if (this.sent.length > 32) this.sent.shift();
  }

  /**
   * The acknowledgement of command `n` (any command; only actions are tracked) for window `window`. Returns the
   * actions acknowledged earlier for the same window: the core drops them for this one.
   */
  ack(n: number, window: number): { n: number; kind: ActionKind }[] {
    const s = this.sent.find((x) => x.n === n);
    if (!s) return [];
    s.window = window;
    s.applies = (window + 1) * this.windowTicks;
    const dropped: { n: number; kind: ActionKind }[] = [];
    for (let i = this.sent.length - 1; i >= 0; i--) {
      const o = this.sent[i];
      if (o === s || o.window !== window) continue;
      dropped.push({ n: o.n, kind: o.kind });
      this.sent.splice(i, 1);
    }
    return dropped;
  }

  /** The command was refused before it reached the core: it holds nothing back. */
  forget(n: number): void {
    const i = this.sent.findIndex((x) => x.n === n);
    if (i >= 0) this.sent.splice(i, 1);
  }

  /** Drops what is long applied. */
  prune(est: number): void {
    for (let i = this.sent.length - 1; i >= 0; i--) {
      const s = this.sent[i];
      if ((s.applies !== null && s.applies < est - 2 * this.windowTicks) || (s.applies === null && est - s.sentAt > ACK_TIMEOUT_TICKS * 4)) this.sent.splice(i, 1);
    }
  }
}
