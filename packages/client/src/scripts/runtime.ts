// One script for one match: the script host behind a worker, fed with the server's views, its commands handed to
// the client's command path. Pure: the worker, the clock and the command path are handed in, so the tests run it
// in Node against the real host and the real match server.
//
// What it guarantees:
// - The script sees exactly the view the server sent for a window (the decoded message, never the client's
//   prediction), once, in order.
// - A command is sent the moment its answer is back on the page (no frame, no timer in between), so it reaches
//   the window it was decided for whenever the script answers inside that window. The script decides on the view
//   of one window boundary; its commands belong into the window that is open then. Every sent command is checked
//   against the server's acknowledgement: `onTime` if it was stamped with the window of its view, `missed`
//   otherwise, and the panel shows both.
// - An answer that comes back after the next view has arrived (the page or the script was slow) is one window
//   late. Its commands are still sent: a script counts on its commands going out (it remembers a cast it sent),
//   and one window later is what it is built to cope with. An answer two or more windows late is dropped: the
//   script has decided twice since, on newer knowledge.
// - A script that fails, runs out of budget or does not answer is halted with a reason; nothing here touches
//   the hand's commands.
import type { AutomationLevelName, Command, PlayerView } from "@cyberlane/protocol";
import type { DrawOp, HaltReason, HostStats, Port, ScriptInit, ScriptPackage, ScriptWorker, ScriptWorkerOptions, SwitchDomain } from "@cyberlane/script-host";
import { HandPriority, type HandCommand } from "@cyberlane/script-host/control";
import type { ErrorPlace } from "./library.ts";
import { declaredFiles, errorPlace } from "./library.ts";
import type { PackageLevel } from "./levels.ts";
import { hostAutomation, levelRefusal } from "./levels.ts";

export const SWITCHES: readonly SwitchDomain[] = ["movement", "attack", "programs", "shop"];

/** Script commands sent per window at most. The server takes six commands a window from a seat, hand and script together. */
export const MAX_SCRIPT_COMMANDS_PER_WINDOW = 4;
/** Instructions a window may use (the host's default limit), for the budget display. */
export const INSTRUCTION_LIMIT = 2_000_000;

/** Where the script's commands go: the same path a hand's commands take. Returns the command number, or null if it was not sent. */
export interface ScriptSink {
  submit(command: Command): number | null;
}

export interface WorkerHandle {
  port: Port;
  terminate(): void;
}

export interface RuntimeOptions {
  package: ScriptPackage;
  params?: unknown;
  /** Hash and level of the locked package, as the library computed them. */
  hash: string;
  level: PackageLevel;
  /** The room's automation level; a package above it is refused here, before any worker exists. */
  roomLevel: AutomationLevelName;
  init: ScriptInit;
  seed?: number;
  /** Where the browser finds wasmoon's glue.wasm: an address of the own server. Node needs none. */
  wasmUri?: string;
  spawn(): WorkerHandle;
  /** The ScriptWorker class of @cyberlane/script-host (handed in so that the host is loaded only when a script runs). */
  createWorker(port: Port, options: ScriptWorkerOptions): ScriptWorker;
  sink: ScriptSink;
  now(): number;
  /** What the script drew in a window, for the player's overlay (never sent anywhere). */
  onDraw?(ops: DrawOp[]): void;
  /** Milliseconds a window may take before the worker is given up (the start has a longer limit of its own, START_TIMEOUT_MS). */
  timeoutMs?: number;
  onChange?(): void;
}

export type RuntimeState = "starting" | "running" | "paused" | "halted" | "refused";

export interface RuntimeStats {
  /** Views handed to the script, and answers that came back. */
  windows: number;
  answers: number;
  /** Commands handed to the command path. */
  commands: number;
  /** Answers with commands that came after the next view (one window late: sent; more: dropped). */
  lateAnswers: number;
  /** Commands sent from answers that were one window late (they are expected to land one window on). */
  lateCommands: number;
  /** Commands not sent: from answers two or more windows late, beyond the per-window cap, or refused by the command path. */
  dropped: number;
  /** Acknowledged commands: stamped with the window of their view, or with a later one. */
  onTime: number;
  missed: number;
  /** Milliseconds from the arrival of a view to its commands handed to the connection (the last 300 answers with commands). */
  answerMs: number[];
  /** Milliseconds from the arrival of a view to the script's answer back on the page, with or without commands (the last 300). */
  roundTripMs: number[];
  /** Milliseconds the worker spent on a window, packing the view and running the script (the last 300). */
  workerMs: number[];
  instructionsLast: number;
  instructionsPeak: number;
  memoryBytes: number;
}

export interface RuntimeView {
  name: string;
  level: PackageLevel;
  hash: string;
  state: RuntimeState;
  /** Why the script does not run: the halt's or the refusal's sentence. */
  reason: string | null;
  /** The Lua error behind a halt, with file and line where it names them. */
  place: ErrorPlace | null;
  paused: boolean;
  /** Which domains the package's level permits at all, and the player's switches. */
  domains: Record<SwitchDomain, boolean>;
  switches: Record<SwitchDomain, boolean>;
  /** Domains in which the hand has priority right now, and for how many seconds more. */
  hand: SwitchDomain[];
  handSeconds: number;
  stats: RuntimeStats;
  /** The script's last lines of output, oldest first. */
  log: string[];
}

const LEVEL_DOMAINS: Record<PackageLevel, Record<SwitchDomain, boolean>> = {
  base: { movement: false, attack: false, programs: false, shop: true },
  noMovement: { movement: false, attack: true, programs: true, shop: true },
  full: { movement: true, attack: true, programs: true, shop: true },
};

const RING = 300;
const LOG_LINES = 60;

function push(ring: number[], v: number): void {
  ring.push(v);
  if (ring.length > RING) ring.shift();
}

export class ScriptRuntime {
  readonly name: string;
  readonly level: PackageLevel;
  readonly hash: string;
  readonly stats: RuntimeStats = { windows: 0, answers: 0, commands: 0, lateAnswers: 0, lateCommands: 0, dropped: 0, onTime: 0, missed: 0, answerMs: [], roundTripMs: [], workerMs: [], instructionsLast: 0, instructionsPeak: 0, memoryBytes: 0 };
  private readonly opts: RuntimeOptions;
  private worker: ScriptWorker | null = null;
  private current: RuntimeState = "starting";
  private reason: string | null = null;
  private halt: HaltReason | null = null;
  private paused = false;
  private readonly switches: Record<SwitchDomain, boolean> = { movement: true, attack: true, programs: true, shop: true };
  private readonly hand: HandPriority;
  private casting?: string;
  private latestTick = -1;
  private latestWindow = -1;
  private readonly tickRate: number;
  private readonly log: string[] = [];
  /** Sent script commands that wait for their acknowledgement: command number to the window they were decided for. */
  private readonly awaiting = new Map<number, number>();
  private hostTimeBefore = 0;
  private disposed = false;

  constructor(opts: RuntimeOptions) {
    this.opts = opts;
    this.name = opts.package.manifest.name;
    this.level = opts.level;
    this.hash = opts.hash;
    this.tickRate = opts.init.tickRate;
    this.hand = new HandPriority(this.tickRate, opts.init.windowTicks);
  }

  get state(): RuntimeState {
    return this.current;
  }

  get haltReason(): HaltReason | null {
    return this.halt;
  }

  /** True if command `n` came from the script (its refusals are the script's to read, not toasts for the player). */
  owns(n: number): boolean {
    return this.awaiting.has(n) || this.recent.has(n);
  }

  private readonly recent = new Set<number>();

  private changed(): void {
    this.opts.onChange?.();
  }

  private say(line: string): void {
    this.log.push(line.length > 300 ? `${line.slice(0, 300)}...` : line);
    if (this.log.length > LOG_LINES) this.log.splice(0, this.log.length - LOG_LINES);
  }

  private setHalt(reason: HaltReason): void {
    if (this.halt) return;
    this.halt = reason;
    this.current = "halted";
    this.reason = reason.message;
    // A window that ran out of instructions used all of them (the host's counters stop at the last whole window).
    if (reason.kind === "budget" && reason.tick >= 0 && /instructions/.test(reason.message)) this.stats.instructionsLast = INSTRUCTION_LIMIT;
    this.worker?.stop();
  }

  /**
   * Checks the level, starts the worker and the script. Never rejects: a package the room does not permit, a
   * package the host refuses and a script that fails while loading all end in a state with a reason.
   */
  async start(): Promise<RuntimeState> {
    const o = this.opts;
    const refusal = levelRefusal(this.name, this.level, o.roomLevel);
    if (refusal) {
      this.current = "refused";
      this.reason = refusal;
      this.changed();
      return this.current;
    }
    try {
      const handle = o.spawn();
      const worker = o.createWorker(handle.port, { timeoutMs: o.timeoutMs ?? 2000, terminate: () => handle.terminate() });
      this.worker = worker;
      const started = await worker.start({
        package: o.package,
        ...(o.params !== undefined ? { params: o.params } : {}),
        init: o.init,
        seed: o.seed ?? 1,
        modeAutomation: hostAutomation(o.roomLevel),
        ...(o.wasmUri !== undefined ? { wasmUri: o.wasmUri } : {}),
      });
      if (this.disposed) {
        worker.stop();
        return this.current;
      }
      for (const line of started.log) this.say(line);
      if (started.hash !== this.hash) {
        // The host hashes what it runs. If that is not what the lobby showed, the script does not run.
        this.setHalt({ kind: "host", message: "The package the host loaded is not the package that was locked (the hashes differ). The script was not started.", detail: "", tick: -1 });
      } else if (started.halt) {
        this.setHalt(started.halt);
      } else {
        // Pause and switches set while the script was starting.
        if (this.paused) worker.setPaused(true);
        for (const d of SWITCHES) if (!this.switches[d]) worker.setSwitch(d, false);
        this.current = this.paused ? "paused" : "running";
      }
    } catch (err) {
      this.current = "refused";
      this.reason = err instanceof Error ? err.message : String(err);
      this.worker?.stop();
    }
    this.changed();
    return this.current;
  }

  /**
   * A view arrived from the server at `arrivedMs`. The script gets this object as it is; its commands, if they
   * come back before the next view, go to the command path.
   */
  onView(view: PlayerView, arrivedMs: number): void {
    this.latestTick = view.tick;
    this.casting = view.self.casting?.program;
    this.hand.advance(view.tick);
    this.latestWindow = view.window;
    const worker = this.worker;
    if (!worker || this.current === "starting" || this.current === "halted" || this.current === "refused") return;
    this.stats.windows++;
    const window = view.window;
    void worker.window(view).then((answer) => {
      if (this.disposed) return;
      this.stats.answers++;
      push(this.stats.roundTripMs, this.opts.now() - arrivedMs);
      for (const line of answer.log) this.say(line);
      for (const m of answer.messages) this.say(`[team] ${m.text}`);
      if (answer.stats) this.noteHostStats(answer.stats);
      const halted = answer.halt ?? worker.haltReason;
      if (halted) {
        this.setHalt(halted);
        this.changed();
        return;
      }
      if (answer.draws.length > 0) this.opts.onDraw?.(answer.draws);
      if (answer.commands.length > 0) {
        const behind = this.latestWindow - window;
        if (behind > 0) this.stats.lateAnswers++;
        if (behind > 1) {
          // Two or more newer views are here: the script has decided again, twice, on newer knowledge.
          this.stats.dropped += answer.commands.length;
        } else {
          let sent = 0;
          for (const command of answer.commands) {
            if (sent >= MAX_SCRIPT_COMMANDS_PER_WINDOW || this.hand.hasPriority(command, this.latestTick, this.casting)) {
              this.stats.dropped++;
              continue;
            }
            const n = this.opts.sink.submit(command);
            if (n === null) {
              this.stats.dropped++;
              continue;
            }
            sent++;
            this.stats.commands++;
            if (behind > 0) this.stats.lateCommands++;
            this.awaiting.set(n, window);
            if (this.awaiting.size > 400) this.awaiting.delete(this.awaiting.keys().next().value as number);
          }
          if (sent > 0) push(this.stats.answerMs, this.opts.now() - arrivedMs);
        }
      }
      this.changed();
    });
  }

  private noteHostStats(s: HostStats): void {
    this.stats.instructionsLast = s.instructionsLast;
    this.stats.instructionsPeak = s.instructionsPeak;
    this.stats.memoryBytes = s.memoryBytes;
    const total = s.packMs + s.luaMs;
    push(this.stats.workerMs, Math.max(0, total - this.hostTimeBefore));
    this.hostTimeBefore = total;
  }

  /** The server acknowledged command `n` into window `w`. */
  onAck(n: number, w: number): void {
    const meant = this.awaiting.get(n);
    if (meant === undefined) return;
    this.awaiting.delete(n);
    this.recent.add(n);
    if (this.recent.size > 200) this.recent.delete(this.recent.values().next().value as number);
    if (w === meant) this.stats.onTime++;
    else this.stats.missed++;
  }

  /** The server refused command `n` before the core saw it. */
  onRefused(n: number): void {
    if (this.awaiting.delete(n)) this.stats.dropped++;
  }

  /** Gives the selected control to the hand immediately, including against outstanding worker answers. */
  noteManual(command: HandCommand): void {
    const input = command.type === "cancel" ? { type: "cancel", program: this.casting } : command;
    const tick = Math.max(0, this.latestTick);
    if (!this.hand.take(input, tick)) return;
    if (this.current === "running" || this.current === "paused") this.worker?.noteManual(input, tick);
    this.changed();
  }

  /**
   * A key of the package's actions went down or up. It is the player's input like a click: the script gets it as
   * an event of its next window, and whatever the script does about it passes the level, the switches and the
   * hand's priority like every other command. A script that is not running gets nothing.
   */
  key(action: string, down: boolean): void {
    if (this.current === "running") this.worker?.deliver({ type: "key", action, down });
  }

  /** Master pause: while paused the script is not run and sends nothing. */
  setPaused(paused: boolean): void {
    if (this.paused === paused) return;
    this.paused = paused;
    this.say(paused ? "-- paused by the player --" : "-- resumed --");
    if (this.current === "running" || this.current === "paused") {
      this.worker?.setPaused(paused);
      this.current = paused ? "paused" : "running";
    }
    this.changed();
  }

  togglePause(): boolean {
    this.setPaused(!this.paused);
    return this.paused;
  }

  get isPaused(): boolean {
    return this.paused;
  }

  /** Switches the script's commands of one domain on or off. */
  setSwitch(domain: SwitchDomain, on: boolean): void {
    if (!SWITCHES.includes(domain)) return;
    this.switches[domain] = on;
    if (this.current === "running" || this.current === "paused") this.worker?.setSwitch(domain, on);
    this.changed();
  }

  /** Everything the match panel shows. */
  view(): RuntimeView {
    const hand: SwitchDomain[] = [];
    let until = 0;
    if (this.current === "running" || this.current === "paused") {
      const priority = this.hand.snapshot();
      for (const d of SWITCHES) {
        const t = priority[d];
        if (t > this.latestTick && LEVEL_DOMAINS[this.level][d]) {
          hand.push(d);
          until = Math.max(until, t);
        }
      }
    }
    return {
      name: this.name,
      level: this.level,
      hash: this.hash,
      state: this.current,
      reason: this.reason,
      place: this.halt && this.halt.detail ? errorPlace(this.halt.detail, declaredFiles(this.opts.package.manifest)) : null,
      paused: this.paused,
      domains: LEVEL_DOMAINS[this.level],
      switches: { ...this.switches },
      hand,
      handSeconds: hand.length > 0 ? Math.max(0, (until - this.latestTick) / this.tickRate) : 0,
      stats: this.stats,
      log: this.log.slice(),
    };
  }

  /** The window of the newest view (the smoke run and the tests read it). */
  get window(): number {
    return this.latestWindow;
  }

  /** Ends the script and its worker (the match is over or was left). */
  dispose(): void {
    if (this.disposed) return;
    this.disposed = true;
    this.worker?.stop();
  }
}

/** Median of a list of measurements; 0 for none. */
export function median(values: number[]): number {
  if (values.length === 0) return 0;
  const s = values.slice().sort((a, b) => a - b);
  return s[Math.floor(s.length / 2)];
}
