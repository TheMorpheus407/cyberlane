// One live match: the world, the real-time tick, command windows, bots, per-seat views and the command log.
//
// Timing. The world advances one tick per 1/30 s (times `speed`, which only tests change). Right after the tick
// that ends a window, synchronously: the window's log line is closed, the state hash of the new window is taken,
// every seat's view is built once, bots answer theirs, humans are sent theirs. Commands that arrive afterwards
// are stamped with the new window and take effect at its end, exactly as in the headless runner, so the log
// replays with `npm run replay`.
import type { Bot } from "@cyberlane/botclient";
import { createBot } from "@cyberlane/botclient";
import type { LogWindow, MatchContent } from "@cyberlane/league";
import { LOG_FORMAT } from "@cyberlane/league";
import type { Snapshot } from "@cyberlane/protocol";
import { toPlayerView, validateCommand, wireView } from "@cyberlane/protocol";
import type { Command, MatchContext, ViewEvent, World } from "@cyberlane/sim";
import {
  atWindowBoundary,
  buildPlayerView,
  createContext,
  createWorld,
  currentWindow,
  hashWorld,
  step,
  submitCommand,
  teamName,
  WINNER_DRAW,
  WINNER_NONE,
} from "@cyberlane/sim";
import { MatchLogWriter } from "./matchlog.ts";

export type SeatPlan = { kind: "human" } | { kind: "bot"; bot: string; lane: string };

/**
 * Commands one seat may submit per window. Below the core's own buffer limit (16 waiting per seat, which can hold
 * two windows at a boundary), so that the core never drops a command the log did not see.
 */
export const MAX_COMMANDS_PER_WINDOW = 6;

/**
 * The clock the tick loop reads and waits on. Real time by default; tests hand in a clock they move themselves
 * (packages/server/test/clock.ts), so that what the loop does at a given time is checked without the machine's pace.
 */
export interface MatchClock {
  /** Milliseconds, monotonic. */
  now(): number;
  setTimeout(fn: () => void, ms: number): unknown;
  clearTimeout(handle: unknown): void;
}

export const REAL_CLOCK: MatchClock = {
  now: () => performance.now(),
  setTimeout: (fn, ms) => setTimeout(fn, ms),
  clearTimeout: (handle) => clearTimeout(handle as ReturnType<typeof setTimeout>),
};

export interface LiveMatchOptions {
  content: MatchContent;
  seed: number;
  seats: SeatPlan[];
  /** 1 = real time. Tests run the clock faster. */
  speed?: number;
  /** Default REAL_CLOCK. */
  clock?: MatchClock;
  /** Path of the command log, or null for none. */
  logFile?: string | null;
  /** A human seat's view at a window boundary (and once more at the end of the match). */
  onView?: (seat: number, snapshot: Snapshot, events: ViewEvent[]) => void;
  onEnd?: (match: LiveMatch) => void;
  /** Test hook: called at every window boundary after the views were built, with the world as it is then. */
  onBoundary?: (match: LiveMatch) => void;
  onBotError?: (seat: number, err: unknown) => void;
  /** An exception inside the tick loop; the match is ended as aborted. */
  onError?: (err: unknown) => void;
}

export type SubmitResult =
  | { ok: true; window: number; seq: number }
  | { ok: false; code: "notRunning" | "matchOver" | "rateLimited" | "badCommand" | "notSeated" };

export interface MatchStats {
  windows: number;
  commands: number;
  /** Commands refused before they reached the core (rate limit, wrong seat, after the end). */
  refused: number;
  /** Wall time of one boundary (hash, views, bots, sending), in milliseconds. */
  boundaryMsMax: number;
  boundaryMsTotal: number;
  /** Times the loop fell so far behind that it dropped the backlog instead of fast-forwarding. */
  lateResets: number;
}

const TICK_RATE_FALLBACK = 30;

function cloneJson<T>(v: T): T {
  return JSON.parse(JSON.stringify(v)) as T;
}

export class LiveMatch {
  readonly ctx: MatchContext;
  readonly world: World;
  readonly content: MatchContent;
  readonly seed: number;
  readonly seats: SeatPlan[];
  readonly stats: MatchStats = { windows: 0, commands: 0, refused: 0, boundaryMsMax: 0, boundaryMsTotal: 0, lateResets: 0 };
  /** True between start() and the end of the match (or stop()). */
  running = false;
  ended = false;
  aborted = false;
  /** The humans were sent the view of the start before the clock (showStart); the first boundary does not repeat it. */
  private shownStart = false;

  private readonly bots: (Bot | null)[];
  private readonly perWindow: number[];
  private readonly log: MatchLogWriter | null;
  private readonly opts: LiveMatchOptions;
  private readonly tickMs: number;
  private readonly maxCatchUp: number;
  private entry: LogWindow | null = null;
  private readonly clock: MatchClock;
  private timer: unknown = null;
  private nextAt = 0;

  constructor(opts: LiveMatchOptions) {
    this.opts = opts;
    this.clock = opts.clock ?? REAL_CLOCK;
    this.content = opts.content;
    this.seed = opts.seed;
    this.ctx = createContext(opts.content.map, opts.content.balance, opts.content.mode, opts.content.pricing);
    if (opts.seats.length !== this.ctx.seats) throw new Error(`match needs ${this.ctx.seats} seats, got ${opts.seats.length}`);
    this.world = createWorld(this.ctx, opts.seed);
    this.seats = opts.seats.slice();
    this.perWindow = new Array<number>(this.ctx.seats).fill(0);
    this.bots = this.seats.map((plan, seat) => {
      if (plan.kind !== "bot") return null;
      const player = this.world.players[seat];
      return createBot(plan.bot, {
        seat,
        team: teamName(player.team),
        slot: player.slot,
        teamSize: this.ctx.teamSize,
        seed: opts.seed,
        tickRate: this.ctx.rules.tickRate,
        windowTicks: this.ctx.windowTicks,
        // Each bot gets its own copy of the public content.
        map: cloneJson(this.ctx.map),
        balance: cloneJson(this.ctx.balance),
        mode: cloneJson(this.ctx.mode),
        pricing: cloneJson(opts.content.pricing),
        lane: plan.lane,
      });
    });
    const tickRate = this.ctx.rules.tickRate || TICK_RATE_FALLBACK;
    const speed = opts.speed ?? 1;
    this.tickMs = 1000 / (tickRate * speed);
    this.maxCatchUp = Math.max(4, Math.ceil(speed * 2));
    this.log = opts.logFile
      ? new MatchLogWriter(opts.logFile, {
          type: "header",
          format: LOG_FORMAT,
          map: opts.content.mapId,
          mode: opts.content.modeId,
          seed: opts.seed,
          tickRate: this.ctx.rules.tickRate,
          windowTicks: this.ctx.windowTicks,
          content: opts.content.fingerprint,
        })
      : null;
  }

  get logFile(): string | null {
    return this.log?.path ?? null;
  }

  get logError(): string | null {
    return this.log?.error ?? null;
  }

  get window(): number {
    return currentWindow(this.ctx, this.world);
  }

  get winnerName(): "A" | "B" | "draw" | null {
    const w = this.world.winner;
    return w === WINNER_NONE ? null : w === WINNER_DRAW ? "draw" : teamName(w);
  }

  start(): void {
    if (this.running || this.ended) return;
    this.running = true;
    this.boundary(!this.shownStart);
    this.nextAt = this.clock.now() + this.tickMs;
    this.schedule();
  }

  /**
   * Before the clock runs: the view of the start for one human seat, or for all, so that a loading client draws the
   * match behind its loading screen. Nothing can change before the clock, so it is the view the clock's first
   * boundary would send.
   */
  showStart(seat?: number): void {
    if (this.running || this.ended) return;
    this.shownStart = true;
    for (let i = 0; i < this.ctx.seats; i++) {
      if ((seat !== undefined && i !== seat) || this.seats[i].kind === "bot") continue;
      const { snapshot, events } = wireView(buildPlayerView(this.ctx, this.world, i));
      this.opts.onView?.(i, snapshot, events);
    }
  }

  /**
   * Accepts a command for a seat into the current window, after the protocol check. Returns the window it was
   * stamped with and its sequence number in the core.
   */
  submit(seat: number, raw: Command): SubmitResult {
    if (!this.running || this.world.winner !== WINNER_NONE) {
      this.stats.refused++;
      return { ok: false, code: this.ended || this.world.winner !== WINNER_NONE ? "matchOver" : "notRunning" };
    }
    if (seat < 0 || seat >= this.ctx.seats) {
      this.stats.refused++;
      return { ok: false, code: "notSeated" };
    }
    // Commands are checked again here, whatever their origin (human, bot): the core must only ever see clean data.
    const checked = validateCommand(raw);
    if (!checked.ok) {
      this.stats.refused++;
      return { ok: false, code: "badCommand" };
    }
    if (this.perWindow[seat] >= MAX_COMMANDS_PER_WINDOW) {
      this.stats.refused++;
      return { ok: false, code: "rateLimited" };
    }
    const env = submitCommand(this.ctx, this.world, seat, checked.value);
    if (!env) {
      // Cannot happen after the checks above; refuse rather than let the log and the world drift apart.
      this.stats.refused++;
      return { ok: false, code: "badCommand" };
    }
    this.perWindow[seat]++;
    this.stats.commands++;
    if (this.entry) (this.entry.c ??= []).push([env.seat, env.seq, env.cmd]);
    return { ok: true, window: env.window, seq: env.seq };
  }

  /** Ends the match early (room closed). Completes the current window so that the log replays to the same state. */
  stop(): void {
    if (this.ended) return;
    this.clearTimer();
    if (this.running) {
      do step(this.ctx, this.world);
      while (this.world.winner === WINNER_NONE && !atWindowBoundary(this.ctx, this.world));
    }
    this.finish(this.world.winner === WINNER_NONE, false);
  }

  /** Advances the match by `ticks` ticks right now, ignoring the clock (tests). */
  advance(ticks: number): void {
    for (let i = 0; i < ticks && this.running; i++) this.tick();
  }

  private schedule(): void {
    if (!this.running) return;
    this.timer = this.clock.setTimeout(this.loop, Math.max(0, this.nextAt - this.clock.now()));
  }

  private clearTimer(): void {
    if (this.timer !== null) this.clock.clearTimeout(this.timer);
    this.timer = null;
  }

  private readonly loop = (): void => {
    this.timer = null;
    if (!this.running) return;
    const now = this.clock.now();
    let steps = 0;
    try {
      while (this.running && now >= this.nextAt && steps < this.maxCatchUp) {
        this.tick();
        this.nextAt += this.tickMs;
        steps++;
      }
    } catch (err) {
      // A fault in the core or a bot must not take the process down with it: this match ends, the server lives.
      this.opts.onError?.(err);
      this.finish(true, false);
      return;
    }
    // Far behind (a stalled process): drop the backlog. A burst of catch-up ticks would only make it worse.
    if (now - this.nextAt > 250) {
      this.nextAt = now + this.tickMs;
      this.stats.lateResets++;
    }
    this.schedule();
  };

  private tick(): void {
    step(this.ctx, this.world);
    if (this.world.winner !== WINNER_NONE) {
      this.finish(false, true);
      return;
    }
    if (atWindowBoundary(this.ctx, this.world)) this.boundary();
  }

  /** `toHumans` false: the humans have this window's view already (the start, see showStart). */
  private boundary(toHumans = true): void {
    const started = performance.now();
    const ctx = this.ctx;
    const world = this.world;
    if (this.entry) this.log?.window(this.entry);
    this.entry = { w: currentWindow(ctx, world), h: hashWorld(world) };
    this.perWindow.fill(0);
    this.stats.windows++;
    for (let seat = 0; seat < ctx.seats; seat++) {
      const bot = this.bots[seat];
      if (!bot && !toHumans) continue;
      const { snapshot, events } = wireView(buildPlayerView(ctx, world, seat));
      if (bot) {
        this.runBot(seat, bot, snapshot, events);
      } else {
        this.opts.onView?.(seat, snapshot, events);
      }
    }
    this.opts.onBoundary?.(this);
    const ms = performance.now() - started;
    this.stats.boundaryMsTotal += ms;
    if (ms > this.stats.boundaryMsMax) this.stats.boundaryMsMax = ms;
  }

  /** A bot gets exactly what a remote client reconstructs from its messages, and its commands take the same path. */
  private runBot(seat: number, bot: Bot, snapshot: Snapshot, events: ViewEvent[]): void {
    let cmds: unknown;
    try {
      cmds = bot.onWindow(toPlayerView(snapshot, events));
    } catch (err) {
      this.bots[seat] = null;
      this.opts.onBotError?.(seat, err);
      return;
    }
    if (!Array.isArray(cmds)) return;
    for (const cmd of cmds) this.submit(seat, cmd as Command);
  }

  private finish(aborted: boolean, sendFinalViews: boolean): void {
    if (this.ended) return;
    this.ended = true;
    this.aborted = aborted;
    this.running = false;
    this.clearTimer();
    if (this.entry) this.log?.window(this.entry);
    this.entry = null;
    this.log?.end({ type: "end", tick: this.world.tick, h: hashWorld(this.world), winner: this.winnerName, aborted });
    if (sendFinalViews) {
      // The match ended inside a window: humans get one last view with the end of the match in it.
      for (let seat = 0; seat < this.ctx.seats; seat++) {
        if (this.bots[seat] || this.seats[seat].kind === "bot") continue;
        const { snapshot, events } = wireView(buildPlayerView(this.ctx, this.world, seat));
        this.opts.onView?.(seat, snapshot, events);
      }
    }
    this.opts.onEnd?.(this);
  }
}
