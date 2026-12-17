// The match between `start` and its clock: a loading screen, so that all players start in sync and the world can
// build up in full. Every human loads the match and says when it is ready; bots are ready
// at once. When all are, a short countdown runs and then the clock starts, the same moment for everybody. A player
// whose loading moves on is waited for however large the download (download sizes do not matter behind a loading
// screen); one that makes no progress for a while, or takes longer than the cap, is not, and joins
// when done, as after a reconnect.
import type { MatchLoading } from "@cyberlane/protocol";
import type { MatchClock } from "./match.ts";

export interface LoadingTimes {
  /** How long the match waits for a player whose loading makes no progress before it starts without it. */
  stallMs: number;
  /** The longest the match waits for anybody, progress or not (a client could report a crawl for ever). */
  capMs: number;
  /** From "everybody is in" to the clock, in match time (a faster match clock shortens it). */
  countdownMs: number;
}

/**
 * The reasons for these times: a client reports every percent it loads, and at the quality Meshy delivers a
 * percent is a few megabytes, so a minute without one means a client that hangs, not a slow line; ten minutes bound
 * the wait even for a large map on a slow line; three seconds of countdown are read at a glance and short enough not
 * to feel like more waiting.
 */
export const DEFAULT_LOADING: LoadingTimes = { stallMs: 60_000, capMs: 600_000, countdownMs: 3_000 };

export class LoadingGate {
  private phase: MatchLoading["phase"] = "loading";
  private readonly progress: number[];
  private readonly ready: boolean[];
  /** Seats the gate still waits for: humans that have not said ready, stalled or left. */
  private readonly awaited: boolean[];
  /** When each seat's loading last moved on (match clock). */
  private readonly movedAt: number[];
  private readonly startedAt: number;
  /** The end of the countdown. */
  private endsAt = 0;
  private timer: unknown = null;
  private readonly times: LoadingTimes;
  private readonly clock: MatchClock;
  private readonly changed: () => void;
  private readonly go: () => void;

  /**
   * `humans`: by seat, true for a human. `changed` is called whenever the status changed (to send it), `go` once,
   * when the clock is to start.
   */
  constructor(humans: readonly boolean[], times: LoadingTimes, clock: MatchClock, changed: () => void, go: () => void) {
    this.times = times;
    this.clock = clock;
    this.changed = changed;
    this.go = go;
    this.progress = humans.map((h) => (h ? 0 : 1));
    this.ready = humans.map((h) => !h);
    this.awaited = humans.slice();
    this.startedAt = clock.now();
    this.movedAt = humans.map(() => this.startedAt);
    this.schedule();
  }

  get running(): boolean {
    return this.phase === "running";
  }

  status(): MatchLoading {
    const now = this.clock.now();
    const until = this.phase === "loading" ? this.latestStart() : this.phase === "countdown" ? this.endsAt : now;
    return { phase: this.phase, ms: Math.max(0, Math.round(until - now)), progress: this.progress.slice(), ready: this.ready.slice() };
  }

  /** A player's own report of how far it has loaded; more than before keeps the match waiting for it. */
  report(seat: number, progress: number): void {
    const p = Math.round(Math.min(1, Math.max(0, progress)) * 100) / 100;
    if (this.ready[seat] || this.progress[seat] === p) return;
    if (p > this.progress[seat]) this.movedAt[seat] = this.clock.now();
    this.progress[seat] = p;
    if (this.phase === "loading") this.schedule();
    this.changed();
  }

  markReady(seat: number): void {
    if (this.ready[seat]) return;
    this.ready[seat] = true;
    this.progress[seat] = 1;
    this.awaited[seat] = false;
    this.changed();
    this.checkAll();
  }

  /** The player reconnected while the others still load: its new page loads again and is waited for. */
  reload(seat: number): void {
    if (this.phase !== "loading") return;
    this.ready[seat] = false;
    this.progress[seat] = 0;
    this.awaited[seat] = true;
    this.movedAt[seat] = this.clock.now();
    this.schedule();
    this.changed();
  }

  /** The player left the room: nobody waits for it any more. */
  drop(seat: number): void {
    this.awaited[seat] = false;
    this.checkAll();
  }

  /** The moment the gate stops waiting for a seat that is still loading. */
  private deadline(seat: number): number {
    return Math.min(this.movedAt[seat] + this.times.stallMs, this.startedAt + this.times.capMs);
  }

  /** When the match starts at the latest: once the last seat still awaited is no longer waited for. */
  private latestStart(): number {
    let latest = this.clock.now();
    for (let seat = 0; seat < this.awaited.length; seat++) if (this.awaited[seat]) latest = Math.max(latest, this.deadline(seat));
    return latest;
  }

  /** The timer for the next seat whose wait runs out. */
  private schedule(): void {
    this.stop();
    let next = Infinity;
    for (let seat = 0; seat < this.awaited.length; seat++) if (this.awaited[seat]) next = Math.min(next, this.deadline(seat));
    if (next === Infinity) return;
    this.timer = this.clock.setTimeout(() => this.expire(), Math.max(0, next - this.clock.now()));
  }

  private expire(): void {
    this.timer = null;
    const now = this.clock.now();
    for (let seat = 0; seat < this.awaited.length; seat++) if (this.awaited[seat] && this.deadline(seat) <= now) this.awaited[seat] = false;
    if (this.awaited.includes(true)) this.schedule();
    else this.countdown();
  }

  stop(): void {
    if (this.timer !== null) this.clock.clearTimeout(this.timer);
    this.timer = null;
  }

  private checkAll(): void {
    if (this.phase === "loading" && !this.awaited.includes(true)) this.countdown();
  }

  private countdown(): void {
    if (this.phase !== "loading") return;
    this.stop();
    if (this.times.countdownMs <= 0) {
      this.start();
      return;
    }
    this.phase = "countdown";
    this.endsAt = this.clock.now() + this.times.countdownMs;
    this.timer = this.clock.setTimeout(() => this.start(), this.times.countdownMs);
    this.changed();
  }

  private start(): void {
    this.timer = null;
    this.phase = "running";
    this.go();
    this.changed();
  }
}
