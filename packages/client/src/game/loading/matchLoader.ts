// Loading a match behind its loading screen: the world, every figure of the roster with its
// effect kit, and the sounds are fetched and prepared, then drawn behind the screen (warmStand.ts) until nothing of
// the start view is still streaming in. The progress goes to the server, which starts the clock for everybody when
// all players are ready (packages/server/src/loading.ts); the screen gives way to the countdown then.
import type { ClientMessage, MatchLoading, MatchStart } from "@cyberlane/protocol";
import type { FigureLibrary } from "../figures.ts";
import { setBuildingStreams } from "../world/buildings/streets.ts";
import type { WorldLibrary } from "../worldLibrary.ts";
import type { DownloadCount } from "./downloads.ts";
import { downloadCount } from "./downloads.ts";
import { loadsInFlight } from "./inFlight.ts";
import type { LoadingScreen, LoadParts, OwnLoading } from "./loadingModel.ts";
import { loadDetail, loadingScreen, loadProgress } from "./loadingModel.ts";
import { LoadingView } from "./loadingView.ts";

/** What the loader needs of the match view (game.ts). */
export interface LoadTarget {
  readonly soundsLoaded: Promise<void>;
  /** The world view stands with the whole kit (or the match draws no world). */
  readonly worldBuilt: boolean;
  /** Frames drawn with the match's view since warmUp(). */
  readonly warmFrames: number;
  /** From now on frames are drawn: the world view is built and streams in what the start view shows. */
  draw(): void;
  /** Everything is drawn once with the next frames, the figures of every seat and the Drones too (warmStand.ts). */
  warmUp(): void;
  /** The clock starts at `at` (performance.now()); `anchored`: the views' tick 0 falls on it. */
  startClock(at: number, anchored: boolean): void;
  drawMapPreview(canvas: HTMLCanvasElement): void;
}

export interface LoaderOptions {
  root: HTMLElement;
  match: MatchStart;
  game: LoadTarget;
  world: WorldLibrary | null;
  figures: FigureLibrary | null;
  send(msg: ClientMessage): void;
}

/** Frames behind the screen before it may end: the effect kits warm their shaders over twelve (sudoFx/shaderWarmup.ts). */
const WARM_FRAMES = 12;
/** Nothing may be in flight for this long before the start view counts as complete. */
const QUIET_MS = 300;
/**
 * A part that never settles (a file that hangs) does not hold the match: the screen moves on after this long
 * without a byte or a model arriving. A large model that is still coming in is waited for, however long it takes.
 */
const STALL_MS = 15_000;
/** The download rate is taken over this much of the recent past. */
const RATE_WINDOW_MS = 1000;
const TICK_MS = 100;
/** The own progress goes to the server at most this often. */
const REPORT_MS = 250;
/** Building files streamed at once behind the screen, and during play (world/buildings/streets.ts). */
const LOADING_STREAMS = 6;
const PLAY_STREAMS = 2;

export class MatchLoader {
  private readonly opts: LoaderOptions;
  private readonly view: LoadingView;
  private readonly own: OwnLoading = { progress: 0, ready: false, detail: "" };
  /** The page's download counters when this match began to load. */
  private readonly base: DownloadCount = downloadCount();
  private readonly samples: { at: number; received: number }[] = [];
  /** Bytes and models that had arrived at the last tick, and when that last changed. */
  private lastArrived = -1;
  private lastByteAt = performance.now();
  private status: MatchLoading | null = null;
  private statusAt = 0;
  private sounds = false;
  private drawing = false;
  private warmSince: number | null = null;
  private quietSince: number | null = null;
  private reportedAt = -Infinity;
  private clockSet = false;
  private readySent = false;
  private timer: number | null;
  /** Redraws at the end of the countdown, so that it ends on time and not with the loader's next tick. */
  private countdownEnd: number | null = null;

  constructor(opts: LoaderOptions) {
    this.opts = opts;
    void opts.game.soundsLoaded.then(() => {
      this.sounds = true;
    });
    setBuildingStreams(LOADING_STREAMS);
    this.view = new LoadingView(opts.root, this.screen(performance.now()), (canvas) => opts.game.drawMapPreview(canvas));
    this.timer = window.setInterval(this.tick, TICK_MS);
  }

  /** The own state, for the smoke run and the measurements. */
  get state(): { progress: number; ready: boolean; phase: MatchLoading["phase"] | null; visible: boolean; drawing: boolean; warming: boolean; streaming: boolean } {
    return { ...this.own, phase: this.status?.phase ?? null, visible: this.screen(performance.now()).visible, drawing: this.drawing, warming: this.warmSince !== null, streaming: loadsInFlight() };
  }

  onStatus(status: MatchLoading): void {
    this.status = status;
    this.statusAt = performance.now();
    if (status.phase === "countdown" && this.countdownEnd === null) this.countdownEnd = window.setTimeout(this.tick, status.ms);
    this.tick();
  }

  dispose(): void {
    setBuildingStreams(PLAY_STREAMS);
    if (this.countdownEnd !== null) window.clearTimeout(this.countdownEnd);
    if (this.timer !== null) window.clearInterval(this.timer);
    this.timer = null;
    this.view.dispose();
  }

  private screen(now: number): LoadingScreen {
    return loadingScreen(this.opts.match, this.status, this.statusAt, this.own, now);
  }

  private readonly tick = (): void => {
    const now = performance.now();
    if (!this.own.ready) this.advance(now);
    this.tell(now);
    const shown = this.screen(now);
    this.view.draw(shown);
    if (this.clockSet && this.status?.phase === "running" && this.timer !== null) {
      window.clearInterval(this.timer);
      this.timer = null;
    }
  };

  private worldParts(): { done: number; total: number } {
    const { match, world } = this.opts;
    return world ? world.progress(match.map) : { done: 0, total: 0 };
  }

  private figureParts(): { done: number; total: number } {
    const { match, figures } = this.opts;
    const ids = [...new Set(match.roster.map((r) => r.figure))];
    const settled = (id: string): boolean => figures === null || figures.state(id) === "ready" || figures.state(id) === "failed";
    return { done: ids.filter(settled).length, total: figures ? ids.length : 0 };
  }

  private parts(now: number): LoadParts {
    const { game } = this.opts;
    const world = this.worldParts();
    const figures = this.figureParts();
    const frames = Math.min(WARM_FRAMES, game.warmFrames);
    const count = downloadCount();
    const received = count.received - this.base.received;
    return {
      bytes: { received, expected: Math.max(received, count.expected - this.base.expected), kept: count.kept - this.base.kept },
      models: { done: world.done + figures.done, total: world.total + figures.total },
      sounds: this.sounds,
      built: this.warmSince !== null && game.worldBuilt,
      frames: { done: frames, total: WARM_FRAMES },
      settled: this.warmSince !== null && game.worldBuilt && frames >= WARM_FRAMES && this.quietSince !== null && now - this.quietSince >= QUIET_MS,
    };
  }

  private advance(now: number): void {
    const { game } = this.opts;
    // The world is built and streams in while the figures and the sounds still load.
    const world = this.worldParts();
    if (world.done >= world.total && !this.drawing) {
      this.drawing = true;
      game.draw();
    }
    const figures = this.figureParts();
    if (this.drawing && figures.done >= figures.total && this.sounds && this.warmSince === null) {
      this.warmSince = now;
      game.warmUp();
    }
    this.quietSince = loadsInFlight() ? null : (this.quietSince ?? now);
    const parts = this.parts(now);
    const arrived = parts.bytes.received + parts.bytes.kept + parts.models.done;
    if (arrived !== this.lastArrived) {
      this.lastArrived = arrived;
      this.lastByteAt = now;
    }
    this.samples.push({ at: now, received: parts.bytes.received });
    while (this.samples.length > 1 && now - this.samples[0].at > RATE_WINDOW_MS) this.samples.shift();
    const first = this.samples[0];
    const rate = now > first.at ? ((parts.bytes.received - first.received) * 1000) / (now - first.at) : 0;
    // Never backwards: a download that starts late adds to what is expected, not to what is missing.
    this.own.progress = Math.max(this.own.progress, loadProgress(parts));
    this.own.detail = loadDetail(parts, rate);
    // Nothing has arrived for a long while before the warm-up (a file that hangs): draw what is there and go on.
    if (this.warmSince === null && now - this.lastByteAt > STALL_MS) {
      this.drawing = true;
      game.draw();
      this.warmSince = now;
      game.warmUp();
    }
    if (this.own.progress >= 1 || (this.warmSince !== null && now - Math.max(this.warmSince, this.lastByteAt) > STALL_MS)) {
      this.own.progress = 1;
      this.own.ready = true;
      setBuildingStreams(PLAY_STREAMS);
    }
  }

  /** Tells the server what it does not know yet; after a reconnect it has forgotten the seat's state. */
  private tell(now: number): void {
    const { match, send, game } = this.opts;
    const s = this.status;
    if (this.own.ready) {
      if (s && !s.ready[match.seat] && (!this.readySent || now - this.reportedAt >= REPORT_MS)) {
        send({ t: "ready" });
        this.readySent = true;
        this.reportedAt = now;
      }
      if (s && s.phase !== "loading" && !this.clockSet) {
        this.clockSet = true;
        if (s.phase === "countdown") game.startClock(this.statusAt + s.ms, true);
        else game.startClock(now, false);
      }
      return;
    }
    const known = s ? Math.round(s.progress[match.seat] * 100) : 0;
    if (Math.round(this.own.progress * 100) !== known && now - this.reportedAt >= REPORT_MS) {
      send({ t: "loading", progress: this.own.progress });
      this.reportedAt = now;
    }
  }
}
