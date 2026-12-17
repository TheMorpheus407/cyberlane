// A match clock the test moves itself (the server's MatchClock seam). Nothing happens unless the test advances it,
// so a test checks what the tick loop does at a given time, independent of how busy the machine is.
import type { MatchClock } from "../src/index.ts";

interface Timer {
  at: number;
  seq: number;
  fn: () => void;
}

/** Timers that fire in one call more than this are a loop that never catches up: an error, not a hang. */
const RUNAWAY = 1_000_000;

export class ManualClock implements MatchClock {
  private t = 0;
  private seq = 0;
  private timers: Timer[] = [];

  now(): number {
    return this.t;
  }

  setTimeout(fn: () => void, ms: number): unknown {
    const timer: Timer = { at: this.t + Math.max(0, ms), seq: this.seq++, fn };
    this.timers.push(timer);
    return timer;
  }

  clearTimeout(handle: unknown): void {
    this.timers = this.timers.filter((t) => t !== handle);
  }

  /** Timers waiting to fire. */
  get pending(): number {
    return this.timers.length;
  }

  private next(limit: number): Timer | null {
    let best: Timer | null = null;
    for (const t of this.timers) if (t.at <= limit && (best === null || t.at < best.at || (t.at === best.at && t.seq < best.seq))) best = t;
    return best;
  }

  /**
   * A punctual event loop: the clock moves `ms` forward, and every timer that falls due on the way runs at its own
   * time, in order (also the ones those timers set).
   */
  advance(ms: number): void {
    const end = this.t + ms;
    for (let fired = 0; ; fired++) {
      if (fired > RUNAWAY) throw new Error("ManualClock: timers keep falling due without the clock moving");
      const timer = this.next(end);
      if (!timer) break;
      this.timers = this.timers.filter((t) => t !== timer);
      this.t = Math.max(this.t, timer.at);
      timer.fn();
    }
    this.t = end;
  }

  /**
   * A stalled process: the clock jumps `ms` forward without anything running in between; then every overdue
   * timer runs at the new time, and so does every timer they set that is due by then.
   */
  stall(ms: number): void {
    this.t += ms;
    for (let fired = 0; ; fired++) {
      if (fired > RUNAWAY) throw new Error("ManualClock: timers keep falling due without the clock moving");
      const timer = this.next(this.t);
      if (!timer) break;
      this.timers = this.timers.filter((t) => t !== timer);
      timer.fn();
    }
  }
}
