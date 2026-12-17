// The script host behind a message port, so that a script runs off the thread that draws the game.
//
// Two halves that speak plain messages (everything in them survives a structured clone):
//   serveScriptHost(port)   runs in the Web Worker (worker-entry.ts does nothing else) and owns the ScriptHost
//   new ScriptWorker(port)  runs in the client and is what its match loop and its interface talk to
//
// The client sends each view of its player; the commands come back as a promise and are submitted when they
// arrive. A script that is slow therefore acts later, never blocks a frame, and cannot hold up the match.
// The client half also keeps the time: a worker that does not answer within `timeoutMs` is terminated and the
// script counts as halted. That is the wall-clock limit which the instruction budget alone cannot give.
import type { PlayerView } from "@cyberlane/sim";
import type { ControlSnapshot, SwitchDomain } from "./control.ts";
import type { HaltReason, HostOptions, HostStats, KeyEvent, Ping, TeamMessage, WindowResult } from "./host.ts";
import type { ScriptHost } from "./host.ts";
import { createScriptHost } from "./host.ts";
import type { AutomationLevel } from "./package.ts";

/** What both a Worker (seen from the page), a worker's global scope and a MessagePort offer. */
export interface Port {
  postMessage(message: unknown): void;
  addEventListener(type: "message", listener: (event: { data: unknown }) => void): void;
}

/** HostOptions without the callbacks: those cannot cross a port. Log lines come back with each window. */
export type WorkerStartOptions = Omit<HostOptions, "onLog" | "onHalt">;

export type TeamEvent = ({ type: "ping" } & Ping) | ({ type: "say" } & TeamMessage);

export type HostRequest =
  | { type: "start"; id: number; options: WorkerStartOptions }
  | { type: "window"; id: number; view: PlayerView }
  | { type: "pause"; paused: boolean }
  | { type: "switch"; domain: SwitchDomain; on: boolean }
  | { type: "manual"; command: { type: string; program?: string }; tick?: number }
  | { type: "deliver"; event: TeamEvent | KeyEvent };

export interface Started {
  hash: string;
  level: AutomationLevel;
  halt: HaltReason | null;
  control: ControlSnapshot;
  /** Lines printed while the package loaded and `on_start` ran. */
  log: string[];
}

export interface WorkerWindow extends WindowResult {
  /** Tick of the view this is the answer to. */
  tick: number;
  halt: HaltReason | null;
  control: ControlSnapshot | null;
  stats: HostStats | null;
}

export type HostReply =
  | ({ type: "started"; id: number } & Started)
  | { type: "refused"; id: number; message: string }
  | ({ type: "window"; id: number } & WorkerWindow);

// ---- the worker's half -----------------------------------------------------------------------------------------

/** Serves one script host on a port. Call it once in a worker with the worker's global scope. */
export function serveScriptHost(port: Port): void {
  let host: ScriptHost | null = null;
  let startLog: string[] = [];
  // Requests are handled strictly in the order they arrive, also across the one asynchronous step (start).
  let queue: Promise<void> = Promise.resolve();
  const handle = async (request: HostRequest): Promise<void> => {
    if (request.type === "start") {
      if (host !== null) {
        port.postMessage({ type: "refused", id: request.id, message: "this worker already runs a script; create a new worker" } satisfies HostReply);
        return;
      }
      startLog = [];
      try {
        const created = await createScriptHost({ ...request.options, onLog: (line) => startLog.push(line) });
        host = created;
        port.postMessage({ type: "started", id: request.id, hash: created.hash, level: created.level, halt: created.haltReason, control: created.controlState(), log: startLog } satisfies HostReply);
      } catch (err) {
        port.postMessage({ type: "refused", id: request.id, message: err instanceof Error ? err.message : String(err) } satisfies HostReply);
      }
      return;
    }
    if (request.type === "window") {
      if (host === null) {
        port.postMessage({ type: "window", id: request.id, tick: request.view.tick, commands: [], pings: [], messages: [], draws: [], log: [], halt: null, control: null, stats: null } satisfies HostReply);
        return;
      }
      const result = host.onWindow(request.view);
      port.postMessage({
        type: "window",
        id: request.id,
        tick: request.view.tick,
        commands: result.commands,
        pings: result.pings,
        messages: result.messages,
        draws: result.draws,
        log: result.log,
        halt: host.haltReason,
        control: host.controlState(),
        stats: { ...host.stats },
      } satisfies HostReply);
      return;
    }
    if (host === null) return;
    if (request.type === "pause") host.setPaused(request.paused);
    else if (request.type === "switch") host.setSwitch(request.domain, request.on);
    else if (request.type === "manual") host.noteManual(request.command, request.tick);
    else if (request.type === "deliver") host.deliver(request.event);
  };
  port.addEventListener("message", (event) => {
    const request = event.data as HostRequest;
    queue = queue.then(() => handle(request)).catch(() => undefined);
  });
}

// ---- the client's half -----------------------------------------------------------------------------------------

/**
 * Milliseconds a start may take by default. In a browser the start is timed from the worker's creation: its module
 * and the Lua runtime's WebAssembly are fetched and compiled inside it, at the match start, next to everything else
 * the match loads; a window's two seconds refused scripts on a slow line or machine before they ran. A script that
 * hangs while it loads is still stopped by the instruction budget.
 */
export const START_TIMEOUT_MS = 20000;

export interface ScriptWorkerOptions {
  /** Milliseconds a window may take before the worker is given up. Default 2000; 0 switches the limit off. */
  timeoutMs?: number;
  /** Milliseconds the start may take before the worker is given up. Default START_TIMEOUT_MS; 0 switches the limit off. */
  startTimeoutMs?: number;
  /** Stops the worker for good: `() => worker.terminate()`. Called once, on a timeout or by `stop`. */
  terminate?: () => void;
  /** Timers, if the globals setTimeout and clearTimeout are not to be used. */
  timers?: { set(fn: () => void, ms: number): unknown; clear(handle: unknown): void };
}

const NO_ANSWER: Omit<WorkerWindow, "tick" | "halt"> = { commands: [], pings: [], messages: [], draws: [], log: [], control: null, stats: null };

interface Waiting {
  tick: number;
  resolve: (reply: HostReply | null) => void;
  timer: unknown;
}

/** The client's handle on a script that runs behind a port. */
export class ScriptWorker {
  private readonly port: Port;
  private readonly timeoutMs: number;
  private readonly startTimeoutMs: number;
  private readonly terminate: (() => void) | undefined;
  private readonly timers: { set(fn: () => void, ms: number): unknown; clear(handle: unknown): void };
  private nextId = 1;
  private readonly waiting = new Map<number, Waiting>();
  private halted: HaltReason | null = null;
  private stopped = false;
  private lastTick = -1;
  /** State of the switches and the hand as of the last answer; null before the script has started. */
  control: ControlSnapshot | null = null;
  /** The host's counters as of the last answer. */
  stats: HostStats | null = null;
  hash = "";

  constructor(port: Port, options: ScriptWorkerOptions = {}) {
    this.port = port;
    this.timeoutMs = options.timeoutMs ?? 2000;
    this.startTimeoutMs = options.startTimeoutMs ?? START_TIMEOUT_MS;
    this.terminate = options.terminate;
    const g = globalThis as unknown as { setTimeout(fn: () => void, ms: number): unknown; clearTimeout(handle: unknown): void };
    this.timers = options.timers ?? { set: (fn, ms) => g.setTimeout(fn, ms), clear: (handle) => g.clearTimeout(handle) };
    port.addEventListener("message", (event) => {
      const reply = event.data as HostReply;
      const waiting = this.waiting.get(reply.id);
      if (!waiting) return;
      this.waiting.delete(reply.id);
      if (waiting.timer !== null) this.timers.clear(waiting.timer);
      waiting.resolve(reply);
    });
  }

  /** Null while the script runs; otherwise why it stopped. A halted script stays halted. */
  get haltReason(): HaltReason | null {
    return this.halted;
  }

  private ask(request: HostRequest & { id: number }, tick: number): Promise<HostReply | null> {
    return new Promise((resolve) => {
      const limit = request.type === "start" ? this.startTimeoutMs : this.timeoutMs;
      const timer = limit > 0 ? this.timers.set(() => this.giveUp(tick, limit), limit) : null;
      this.waiting.set(request.id, { tick, resolve, timer });
      this.port.postMessage(request);
    });
  }

  /** The worker did not answer in time: it is terminated, and every question still open is answered with nothing. */
  private giveUp(tick: number, limit: number): void {
    if (this.stopped) return;
    this.halted = { kind: "budget", message: `The script did not answer within ${limit} ms and was stopped.`, detail: "", tick };
    this.shutDown();
  }

  private shutDown(): void {
    this.stopped = true;
    for (const waiting of this.waiting.values()) {
      if (waiting.timer !== null) this.timers.clear(waiting.timer);
      waiting.resolve(null);
    }
    this.waiting.clear();
    if (this.terminate) this.terminate();
  }

  /**
   * Starts the script. Rejects if the package is refused (malformed, or it asks for more than the mode permits)
   * or the worker does not answer in time; a script that fails while it loads gives a result with `halt` set.
   */
  async start(options: WorkerStartOptions): Promise<Started> {
    if (this.stopped) throw new Error("this script worker was stopped");
    const reply = await this.ask({ type: "start", id: this.nextId++, options }, -1);
    if (reply === null) throw new Error(this.halted?.message ?? "the script worker was stopped");
    if (reply.type === "refused") throw new Error(reply.message);
    if (reply.type !== "started") throw new Error("unexpected answer to start");
    this.hash = reply.hash;
    this.control = reply.control;
    this.halted = reply.halt;
    return { hash: reply.hash, level: reply.level, halt: reply.halt, control: reply.control, log: reply.log };
  }

  /** One command window: sends the view, resolves with the script's commands. Never rejects. */
  async window(view: PlayerView): Promise<WorkerWindow> {
    this.lastTick = view.tick;
    if (this.stopped || this.halted) return { ...NO_ANSWER, tick: view.tick, halt: this.halted };
    const reply = await this.ask({ type: "window", id: this.nextId++, view }, view.tick);
    if (reply === null || reply.type !== "window") return { ...NO_ANSWER, tick: view.tick, halt: this.halted };
    if (reply.control) this.control = reply.control;
    if (reply.stats) this.stats = reply.stats;
    if (reply.halt) this.halted = reply.halt;
    return { tick: reply.tick, commands: reply.commands, pings: reply.pings, messages: reply.messages, draws: reply.draws, log: reply.log, halt: reply.halt, control: reply.control, stats: reply.stats };
  }

  private tell(request: HostRequest): void {
    if (!this.stopped) this.port.postMessage(request);
  }

  /** Master pause: while paused the script is not run and sends nothing. */
  setPaused(paused: boolean): void {
    this.tell({ type: "pause", paused });
  }

  /** Switches the script's commands of one domain on or off. */
  setSwitch(domain: SwitchDomain, on: boolean): void {
    this.tell({ type: "switch", domain, on });
  }

  /** The player issued a command by hand: the script's commands of that domain are held back for a second. */
  noteManual(command: { type: string; program?: string }, tick?: number): void {
    this.tell({ type: "manual", command, tick: tick ?? (this.lastTick >= 0 ? this.lastTick : undefined) });
  }

  /** A ping or a team message of a team mate, or a key of the player; the script gets it as an event of its next window. */
  deliver(event: TeamEvent | KeyEvent): void {
    this.tell({ type: "deliver", event });
  }

  /** Ends the script and its worker. */
  stop(): void {
    if (this.stopped) return;
    if (!this.halted) this.halted = { kind: "host", message: "The script was stopped.", detail: "", tick: this.lastTick };
    this.shutDown();
  }
}
