// The script host: one locked script package, one Lua state, one player.
//
// Per command window the embedder hands over the player's filtered view and gets back the commands the script
// wants to send. The host sits between the two and enforces what the client owes the game: the automation
// level of the package, the assistance switches, the pause and the priority of the hand. Everything else (is
// the target in range, is there a charge, may this be bought here) is the rules core's business, which checks
// a script's commands exactly like a hand's.
//
// The host never throws at the embedder after it was created. A script that fails, runs too long or needs too
// much memory is halted with a reason; the player's own input is not touched by any of this.
import type { BalanceData, BuildRequest, CatalogueStep, Command, MapData, ModeData, PlayerView, PricingData, TeamName } from "@cyberlane/sim";
import { createPreview, DEFAULT_PRICING, isWellFormed } from "@cyberlane/sim";
import { Interner, Writer, writeAny } from "./codec.ts";
import type { BlockReason, ControlSnapshot, GateView, HandCommand, SwitchDomain } from "./control.ts";
import { Control, domainOf, levelWithin, modeLevel } from "./control.ts";
import type { DrawOp } from "./draw.ts";
import { readDraws } from "./draw.ts";
import { nowMs, utf8Encoder } from "./env.ts";
import type { AutomationLevel, LockedPackage, ScriptPackage } from "./package.ts";
import { API_VERSION, canonicalJson, lockPackage } from "./package.ts";
import { encodeViewFast } from "./encoder.generated.ts";
import { decoderLua, encodeView } from "./schema.ts";
import { hostVariant, preludeForVariant } from "./performance.ts";
import { sha256Hex } from "./sha256.ts";
import { NATIVE_RUNTIME_HASH } from "./native-fingerprint.generated.ts";
import { API_SOURCE, LIBRARY, PRELUDE_SOURCE } from "./stdlib.generated.ts";
import type { CallResult } from "./vm.ts";
import { LuaVm } from "./vm.ts";

/** What every player knows before the match. The same data a TypeScript bot receives as its `init`. */
export interface ScriptInit {
  seat: number;
  team: TeamName;
  /** Index within the team. */
  slot: number;
  teamSize: number;
  tickRate: number;
  windowTicks: number;
  map: MapData;
  /** The balance numbers in effect (with the mode's overrides). */
  balance: BalanceData;
  mode: ModeData;
  /** The published price coefficients; left out, the pricing shipped with the rules core is used. */
  pricing?: PricingData;
}

export interface HostLimits {
  /** VM instructions a script may use per command window (events and on_window together). */
  instructionsPerWindow: number;
  /** VM instructions for loading the package and running on_start. */
  instructionsAtStart: number;
  /** Bytes of memory the Lua state may hold. */
  memoryBytes: number;
  /**
   * Milliseconds one command window may take (the start: ten times as long); 0 for no limit. The count bounds what
   * a script computes, and it is the same on every machine; it does not bound time, because a single
   * instruction can sort a large table or copy a large text. This limit does, and it depends on the machine:
   * set it far above what a script needs, as a safety net. In a browser the worker's timeout does the same job.
   */
  millisecondsPerWindow: number;
}

export const DEFAULT_LIMITS: HostLimits = {
  instructionsPerWindow: 2_000_000,
  instructionsAtStart: 20_000_000,
  memoryBytes: 64 * 1024 * 1024,
  millisecondsPerWindow: 0,
};

/** The start compiles the helper library and the package: it may take this many times the time of a window. */
const START_TIME_FACTOR = 10;

/** Instructions booked for one price preview, validation or breakdown the host computes for the script. */
const PREVIEW_COST = 10_000;
/** Commands of one window that are looked at; a script that sends more gets the rest back as blocked. */
const MAX_COMMANDS = 16;
const MAX_SAY_CHARS = 200;

export interface HaltReason {
  /** error: the script raised an error. budget, memory: a limit. crash: the Lua runtime failed. host: a fault of the host itself. */
  kind: "error" | "budget" | "memory" | "crash" | "host";
  /** One sentence for the player. */
  message: string;
  /** The Lua error with its stack trace, if there is one. */
  detail: string;
  /** Tick of the window in which it happened; -1 for the start. */
  tick: number;
}

export interface Ping {
  seat: number;
  x: number;
  y: number;
  kind: string;
}

export interface TeamMessage {
  seat: number;
  text: string;
}

/** A key the package declared (manifest "keys"), pressed or released by its own player. */
export interface KeyEvent {
  type: "key";
  action: string;
  down: boolean;
}

/** Key events one window passes on; a player's ten fingers need fewer. */
const MAX_KEYS_PER_WINDOW = 8;

export interface WindowResult {
  /** Commands to submit for the player, already inside the package's automation level. */
  commands: Command[];
  /** Pings and team messages the script wants to send. The rules core has no such commands yet; the embedder relays them. */
  pings: Ping[];
  messages: TeamMessage[];
  /** What the script drew for its own player, checked and capped (draw.ts). The client draws it; nothing else sees it. */
  draws: DrawOp[];
  /** Lines the script printed. */
  log: string[];
}

export interface HostStats {
  windows: number;
  /** VM instructions of the last window and the most any window used. */
  instructionsLast: number;
  instructionsPeak: number;
  instructionsAtStart: number;
  /** VM instructions of all windows together. */
  instructionsTotal: number;
  memoryBytes: number;
  memoryPeakBytes: number;
  /** Commands passed on and held back so far. */
  commands: number;
  blocked: number;
  /** Measured time, for profiling only: packing the views, and running the Lua side (unpacking and the script). */
  packMs: number;
  luaMs: number;
}

export interface HostOptions {
  /** The script package; it is checked, hashed and locked here unless it already is. */
  package: ScriptPackage | LockedPackage;
  /** Fixed with the package and given to the script as `init.params`: the role to play, for example. */
  params?: unknown;
  init: ScriptInit;
  /** Seed of the script's math.random. The match seed is not known to a client; any number will do. */
  seed?: number;
  limits?: Partial<HostLimits>;
  /** `automation` of the mode (content/modes.json). The package is refused if it asks for more than the mode permits. */
  modeAutomation?: string;
  /** Where a browser finds wasmoon's glue.wasm. */
  wasmUri?: string;
  onLog?: (line: string) => void;
  onHalt?: (reason: HaltReason) => void;
}

const EMPTY: WindowResult = Object.freeze({
  commands: Object.freeze([]) as unknown as Command[],
  pings: Object.freeze([]) as unknown as Ping[],
  messages: Object.freeze([]) as unknown as TeamMessage[],
  draws: Object.freeze([]) as unknown as DrawOp[],
  log: Object.freeze([]) as unknown as string[],
});

const libraryHashCache = new Map<string, string>();

/** Hash of the Lua code that ships with the host and runs next to every script. */
export function libraryHash(): string {
  const variant = hostVariant();
  let hash = libraryHashCache.get(variant);
  if (hash !== undefined) return hash;
  const names = Object.keys(LIBRARY).sort();
  const text = [preludeForVariant(PRELUDE_SOURCE, variant), API_SOURCE,
    ...(variant === "native" ? [NATIVE_RUNTIME_HASH] : []),
    ...names.map((n) => n + "\n" + LIBRARY[n])].map((p) => p.length + ":" + p).join("\n");
  hash = sha256Hex(utf8Encoder.encode(text));
  libraryHashCache.set(variant, hash);
  return hash;
}

function isLocked(pkg: ScriptPackage | LockedPackage): pkg is LockedPackage {
  return typeof (pkg as LockedPackage).hash === "string" && Object.isFrozen(pkg);
}

/** Checks, hashes and locks a package with its parameters, as the host does at match start. */
export function lock(pkg: ScriptPackage, params?: unknown): LockedPackage {
  return lockPackage(pkg, params, libraryHash());
}

interface Seen {
  augments: string;
  programs: unknown[];
  programsText: string | null;
}

interface StatusEvent {
  type: "status";
  tick: number;
  target: number;
  change: "applied" | "removed";
  kind: string;
  name: string;
  value: number;
  hostile: boolean;
}

type HostEvent = StatusEvent | { type: "blocked"; tick: number; command: string; reason: BlockReason } | ({ type: "ping"; tick: number } & Ping) | { type: "say"; tick: number; seat: number; text: string } | (KeyEvent & { tick: number });

export class ScriptHost {
  readonly package: LockedPackage;
  readonly level: AutomationLevel;
  readonly limits: HostLimits;
  private readonly vm: LuaVm;
  private readonly encodeView: typeof encodeView;
  private readonly dispatch: number;
  private readonly control: Control;
  private readonly init: ScriptInit;
  private readonly strings = new Interner();
  private readonly body = new Writer(1 << 16);
  private readonly onLog?: (line: string) => void;
  private readonly onHalt?: (reason: HaltReason) => void;
  private halted: HaltReason | null = null;
  private lastControl = "";
  private readonly builds: (Seen | undefined)[] = [];
  /** Statuses per unit handle as of the last window, as "kind|name|hostile" to value. */
  private statuses = new Map<number, Map<string, number>>();
  private pending: HostEvent[] = [];
  private lastTick = 0;
  private lastPingTick = -1e9;
  private lastSayTick = -1e9;
  readonly stats: HostStats = {
    windows: 0,
    instructionsLast: 0,
    instructionsPeak: 0,
    instructionsAtStart: 0,
    instructionsTotal: 0,
    memoryBytes: 0,
    memoryPeakBytes: 0,
    commands: 0,
    blocked: 0,
    packMs: 0,
    luaMs: 0,
  };

  private constructor(vm: LuaVm, dispatch: number, pkg: LockedPackage, options: HostOptions, limits: HostLimits) {
    this.vm = vm;
    this.encodeView = vm.variant === "baseline" ? encodeView : encodeViewFast;
    this.dispatch = dispatch;
    this.package = pkg;
    this.level = pkg.manifest.automation;
    this.limits = limits;
    this.init = options.init;
    this.control = new Control(this.level, options.init.tickRate, options.init.windowTicks);
    this.onLog = options.onLog;
    this.onHalt = options.onHalt;
  }

  /**
   * Locks the package, loads it into the runtime's Lua state and runs `on_start`. Throws only if the package
   * cannot be locked, asks for more than the mode permits, or the runtime was used before. A script that fails
   * while loading gives a host that is halted with the reason.
   */
  static start(runtime: LuaRuntime, options: HostOptions): ScriptHost {
    const pkg = isLocked(options.package) ? options.package : lock(options.package, options.params);
    const allowed = modeLevel(options.modeAutomation);
    if (options.modeAutomation !== undefined && !levelWithin(pkg.manifest.automation, allowed)) {
      throw new Error(
        allowed === null
          ? `this mode is played by hand: no script may run (package "${pkg.manifest.name}")`
          : `this mode permits scripts up to the level "${allowed}", and the package "${pkg.manifest.name}" asks for "${pkg.manifest.automation}"`,
      );
    }
    const limits: HostLimits = { ...DEFAULT_LIMITS, ...options.limits };
    const vm = runtime.take();
    vm.memoryLimit = limits.memoryBytes;
    if (vm.luaVersion !== 504) throw new Error(`the Lua runtime reports version ${vm.luaVersion}, expected 504 (Lua 5.4)`);
    const init = options.init;
    // The team size is part of the price (control is worth what the allies add on a held target): without it
    // a script's preview in a team mode is lower than what the rules core charges, and its purchases are refused.
    const preview = createPreview(init.balance, init.pricing ?? DEFAULT_PRICING, init.windowTicks, init.teamSize);
    // Set below, once the host exists; the host function needs its interner.
    let host: ScriptHost | null = null;
    const hostFn = vm.hostFunction((op, arg) => {
      vm.charge(PREVIEW_COST);
      const h = host as ScriptHost;
      let reply: unknown;
      const value = JSON.parse(arg) as unknown;
      if (op === "price" || op === "explain") {
        const r = preview.explain(fixBuild(value));
        if ("reason" in r) reply = { reason: r.reason, errors: r.errors };
        else reply = op === "price" ? { price: r.total } : { breakdown: r };
      } else if (op === "validate") {
        const r = preview.validate(value);
        reply = r.ok ? { ok: true } : { ok: false, errors: r.errors };
      } else if (op === "catalogue") {
        const cat = preview.catalogue(fixBuild(value) as BuildRequest);
        reply = {
          catalogue: {
            price: cat.price,
            standing: cat.standing,
            stats: cat.stats.map((s) => ({ ...s, up: s.up ? stripStepBuild(s.up) : null, down: s.down ? stripStepBuild(s.down) : null })),
            programs: cat.programs.map((p) => ({
              ...p,
              steps: p.steps.map(stripStepBuild),
              remove: p.remove ? stripStepBuild(p.remove) : null,
            })),
            additions: cat.additions.map(stripStepBuild),
            steps: cat.steps.map(stripStepBuild),
          },
        };
      } else if (op === "step") {
        const req = value as { build?: unknown; id?: unknown };
        const step = typeof req?.id === "string" ? preview.findStep(fixBuild(req.build) as BuildRequest, req.id) : null;
        reply = step ? { step } : {};
      } else if (op === "describeAmount") {
        const req = value as { amount?: unknown; augments?: unknown };
        const aug = req?.augments && typeof req.augments === "object" && !Array.isArray(req.augments) ? (req.augments as Record<string, number>) : {};
        reply = { breakdown: preview.describeAmount(req?.amount, aug) };
      } else {
        throw new Error("unknown host function");
      }
      return h.packet((w) => writeAny(w, h.strings, reply));
    });
    vm.beginBudget(limits.instructionsAtStart, limits.millisecondsPerWindow * START_TIME_FACTOR);
    const prelude = vm.compile(preludeForVariant(PRELUDE_SOURCE, vm.variant), "=host.prelude");
    const entries = must(vm.call(prelude, [decoderLua(), { ref: hostFn }, ...(vm.variant === "native" ? [{ref: vm.viewDecoder()}] : [])], true), "host prelude");
    const dispatch = Number(must(vm.call(Number(entries), [1], true), "host prelude"));
    vm.setTraceback(Number(must(vm.call(Number(entries), [2], true), "host prelude")));
    host = new ScriptHost(vm, dispatch, pkg, options, limits);
    host.start(options.seed ?? 1);
    return host;
  }

  private start(seed: number): void {
    const vm = this.vm;
    const pkg = this.package;
    const add = (name: string, source: string): boolean => this.guard(vm.call(this.dispatch, [1, name, source]), -1) !== null;
    if (!add("cyberlane", API_SOURCE)) return;
    for (const name of Object.keys(LIBRARY).sort()) if (!add(name, LIBRARY[name])) return;
    for (const name of Object.keys(pkg.modules).sort()) if (!add(name, pkg.modules[name])) return;
    const main = pkg.main.slice(0, -4).split("/").join(".");
    if (!add(main, pkg.mainSource)) return;
    const init = this.init;
    const config = {
      seed: seed | 0,
      main,
      control: this.control.snapshot(),
      init: {
        apiVersion: API_VERSION,
        seat: init.seat,
        team: init.team,
        slot: init.slot,
        teamSize: init.teamSize,
        tickRate: init.tickRate,
        windowTicks: init.windowTicks,
        map: init.map,
        balance: init.balance,
        mode: init.mode,
        params: pkg.params ?? {},
        level: this.level,
        package: { name: pkg.manifest.name, version: pkg.manifest.version ?? "", hash: pkg.hash },
      },
    };
    this.lastControl = canonicalJson(config.control);
    const text = this.guard(vm.call(this.dispatch, [2, this.packetParts((w) => writeAny(w, this.strings, config))]), -1);
    this.stats.instructionsAtStart = vm.instructions;
    try {
      if (text !== null) this.takeOutput(text, null);
    } catch (err) {
      this.halt({ kind: "host", message: "The script host failed; the script was stopped.", detail: String(err), tick: -1 });
    }
  }

  /** Builds a packet (header of new texts, then the body) as one byte string: the reply of a host function. */
  private packet(write: (w: Writer) => void): Uint8Array {
    const parts = this.packetParts(write);
    const all = new Uint8Array(parts[0].length + parts[1].length);
    all.set(parts[0]);
    all.set(parts[1], parts[0].length);
    return all;
  }

  private packetParts(write: (w: Writer) => void): Uint8Array[] {
    this.strings.begin();
    this.body.reset();
    write(this.body);
    return [this.strings.finish(), this.body.done()];
  }

  /** Null and a halted host if the call failed, else the call's text. */
  private guard(result: CallResult, tick: number): string | null {
    if (result.ok) return result.value;
    const sentence: Record<typeof result.kind, string> = {
      error: "The script stopped with an error.",
      budget: this.vm.timedOut
        ? tick < 0
          ? `The script ran longer than ${this.limits.millisecondsPerWindow * START_TIME_FACTOR} ms while starting.`
          : `The script ran longer than ${this.limits.millisecondsPerWindow} ms in one command window.`
        : tick < 0
          ? `The script used more than ${this.limits.instructionsAtStart} instructions while starting.`
          : `The script used more than ${this.limits.instructionsPerWindow} instructions in one command window.`,
      memory: `The script needs more than ${Math.round(this.limits.memoryBytes / 1048576)} MB of memory.`,
      crash: "The Lua runtime failed.",
    };
    // What the script printed before it failed is the first thing its author wants to read. After an error or
    // a spent budget the Lua state is intact and can hand the lines over; after the other two it is not asked.
    if (result.kind === "error" || result.kind === "budget") {
      try {
        this.vm.beginBudget(200_000);
        const said = this.vm.call(this.dispatch, [4]);
        if (said.ok && said.value) this.lastWords = this.takeOutput(said.value, null).log;
      } catch {
        // The halt is reported without them.
      }
    }
    this.halt({ kind: result.kind, message: sentence[result.kind], detail: result.message, tick });
    return null;
  }

  private halt(reason: HaltReason): void {
    if (this.halted !== null) return;
    this.halted = reason;
    try {
      this.onHalt?.(reason);
    } catch {
      // A listener's fault is not the script's.
    }
  }

  /** Lines the script printed in the call that halted it. */
  private lastWords: string[] = [];

  /** Null while the script runs; otherwise why it was halted. A halted script stays halted. */
  get haltReason(): HaltReason | null {
    return this.halted;
  }

  get hash(): string {
    return this.package.hash;
  }

  // ---- what a client's interface calls -------------------------------------------------------------------------

  /** Master pause: while paused the script is not run and sends nothing. */
  setPaused(paused: boolean): void {
    this.control.setPaused(paused);
  }

  /** Switches the script's commands of one domain on or off: "movement", "attack", "programs" or "shop". */
  setSwitch(domain: SwitchDomain, on: boolean): void {
    this.control.setSwitch(domain, on);
  }

  /**
   * Tells the host that the player issued a command by hand. For one second from `tick` (default: the tick of
   * the last view) the script's commands in that command's domain are held back.
   */
  noteManual(command: HandCommand, tick?: number): void {
    this.control.noteManual(command, tick ?? this.lastTick);
  }

  /** Level, pause, switches and the hand's priority as they are now. */
  controlState(): ControlSnapshot {
    return this.control.snapshot();
  }

  /**
   * Hands the script a ping or a team message of a team mate, or a key of its own player; it arrives as an event
   * in the next window. A key the package did not declare, a key while paused and keys beyond the window's
   * share are dropped: the key is the player's input, and it does nothing where no running script waits for it.
   */
  deliver(event: ({ type: "ping" } & Ping) | ({ type: "say" } & TeamMessage) | KeyEvent): void {
    if (this.pending.length >= 64) return;
    if (event.type === "key") {
      const declared = this.package.manifest.keys?.some((k) => k.id === event.action) === true;
      const keys = this.pending.filter((e) => e.type === "key").length;
      if (!declared || this.control.isPaused() || keys >= MAX_KEYS_PER_WINDOW) return;
      this.pending.push({ type: "key", tick: this.lastTick, action: event.action, down: event.down === true });
      return;
    }
    this.pending.push({ ...event, tick: this.lastTick } as HostEvent);
  }

  // ---- the window ---------------------------------------------------------------------------------------------

  /**
   * One command window: the script's `on_event` for every event of the window and then `on_window`. Returns the
   * commands that passed the level, the switches and the hand's priority. Never throws.
   */
  onWindow(view: PlayerView): WindowResult {
    if (this.halted !== null) return EMPTY;
    this.lastTick = view.tick;
    const gateView = makeGateView(view);
    this.control.observe(gateView);
    if (this.control.isPaused()) {
      // Nothing is remembered across a pause: the script wakes up with the view of that moment.
      this.statuses.clear();
      this.pending.length = 0;
      return EMPTY;
    }
    try {
      const t0 = nowMs();
      const events = this.hostEvents(view);
      const control = this.control.snapshot();
      const controlText = canonicalJson(control);
      const parts = this.packetParts((w) => {
        w.need(1);
        if (controlText !== this.lastControl) {
          this.lastControl = controlText;
          w.u8(1);
          writeAny(w, this.strings, control);
        } else {
          w.u8(0);
        }
        this.encodeView(w, this.strings, events.length > 0 ? { ...view, events: (view.events as unknown[]).concat(events) } : view);
        this.encodeBuilds(w, view);
      });
      const t1 = nowMs();
      this.vm.beginBudget(this.limits.instructionsPerWindow, this.limits.millisecondsPerWindow);
      const text = this.guard(this.vm.call(this.dispatch, [3, parts]), view.tick);
      const stats = this.stats;
      stats.packMs += t1 - t0;
      stats.luaMs += nowMs() - t1;
      stats.instructionsTotal += this.vm.instructions;
      stats.windows++;
      stats.instructionsLast = this.vm.instructions;
      if (this.vm.instructions > stats.instructionsPeak) stats.instructionsPeak = this.vm.instructions;
      stats.memoryBytes = this.vm.memoryUsed;
      stats.memoryPeakBytes = this.vm.memoryPeak;
      if (text === null) return this.lastWords.length > 0 ? { ...EMPTY, log: this.lastWords } : EMPTY;
      if (text === "") return EMPTY;
      return this.takeOutput(text, gateView);
    } catch (err) {
      const detail = err instanceof Error ? (err.stack ?? err.message) : String(err);
      this.halt({ kind: "host", message: "The script host failed; the script was stopped.", detail, tick: view.tick });
      return EMPTY;
    }
  }

  /** Sends the builds that changed since the script last saw them. */
  private encodeBuilds(w: Writer, view: PlayerView): void {
    const countAt = w.pos;
    w.need(1);
    w.u8(0);
    let count = 0;
    for (const p of view.players) {
      const build = p.build;
      let augments = "";
      for (const k in build.augments) augments += k + ":" + build.augments[k] + ";";
      const seen = this.builds[p.seat];
      let same = seen !== undefined && seen.augments === augments && seen.programs.length === build.programs.length;
      let programsText: string | null = null;
      if (same && seen) {
        for (let i = 0; i < build.programs.length; i++) {
          if (seen.programs[i] === build.programs[i]) continue;
          // Not the same objects (a view that came over the wire is rebuilt): compare by content.
          programsText = JSON.stringify(build.programs);
          seen.programsText ??= JSON.stringify(seen.programs);
          same = seen.programsText === programsText;
          break;
        }
      }
      if (same) {
        if (seen) seen.programs = build.programs;
        continue;
      }
      this.builds[p.seat] = { augments, programs: build.programs, programsText };
      w.need(4);
      w.i32(p.seat);
      writeAny(w, this.strings, build);
      count++;
    }
    w.bytes[countAt] = count;
  }

  /** Events the host makes itself: statuses that came and went, commands it held back, pings and messages. */
  private hostEvents(view: PlayerView): HostEvent[] {
    const out = this.pending;
    this.pending = [];
    const before = this.statuses;
    const now = new Map<number, Map<string, number>>();
    for (const e of view.entities) {
      const old = before.get(e.id);
      if (e.effects.length === 0 && old === undefined) continue;
      const current = new Map<string, number>();
      for (const fx of e.effects) {
        const key = fx.kind + "|" + fx.name + "|" + (fx.hostile ? 1 : 0);
        current.set(key, fx.value);
        if (old === undefined || !old.has(key)) {
          out.push({ type: "status", tick: view.tick, target: e.id, change: "applied", kind: fx.kind, name: fx.name, value: fx.value, hostile: fx.hostile });
        }
      }
      if (old !== undefined) {
        for (const [key, value] of old) {
          if (current.has(key)) continue;
          const [kind, name, hostile] = key.split("|");
          out.push({ type: "status", tick: view.tick, target: e.id, change: "removed", kind, name, value, hostile: hostile === "1" });
        }
      }
      if (current.size > 0) now.set(e.id, current);
    }
    // A unit that left the view takes its statuses with it; nothing is reported about what cannot be seen.
    this.statuses = now;
    return out;
  }

  /** Reads what the script queued, and passes on what its level, the switches and the hand allow. */
  private takeOutput(text: string, view: GateView | null): WindowResult {
    if (text === "") return EMPTY;
    const out = JSON.parse(text) as { c?: unknown; p?: unknown; s?: unknown; d?: unknown; l?: unknown };
    const result: WindowResult = { commands: [], pings: [], messages: [], draws: [], log: [] };
    if (Array.isArray(out.l)) {
      for (const line of out.l) {
        if (typeof line !== "string") continue;
        result.log.push(line);
        try {
          this.onLog?.(line);
        } catch {
          // A listener's fault is not the script's.
        }
      }
    }
    // Before the first window there is no view to act on: commands queued by on_start are dropped.
    if (view === null) return result;
    const tick = view.tick;
    const block = (command: string, reason: BlockReason): void => {
      this.stats.blocked++;
      if (this.pending.length < 64) this.pending.push({ type: "blocked", tick, command, reason });
    };
    const commands = Array.isArray(out.c) ? out.c : [];
    for (let i = 0; i < commands.length; i++) {
      const raw = commands[i] as { type?: unknown; build?: unknown } | null;
      const type = raw !== null && typeof raw === "object" && typeof raw.type === "string" ? raw.type : "?";
      if (i >= MAX_COMMANDS) {
        block(type, "tooMany");
        continue;
      }
      if (type === "?" || raw === null || domainOf(type) === null || domainOf(type) === "comms") {
        block(type, "malformed");
        continue;
      }
      const reason = this.control.gate(raw as { type: string }, view);
      if (reason !== null) {
        block(type, reason);
        continue;
      }
      if (type === "quote" || type === "commit") raw.build = fixBuild(raw.build);
      if (!isWellFormed(raw)) {
        block(type, "malformed");
        continue;
      }
      result.commands.push(raw);
      this.stats.commands++;
    }
    const pings = Array.isArray(out.p) ? out.p : [];
    const says = Array.isArray(out.s) ? out.s : [];
    const second = this.init.tickRate;
    for (const raw of pings as { x?: unknown; y?: unknown; kind?: unknown }[]) {
      const reason = this.control.gate({ type: "ping" }, view);
      if (reason !== null) block("ping", reason);
      else if (typeof raw?.x !== "number" || typeof raw.y !== "number" || tick - this.lastPingTick < second) block("ping", "tooMany");
      else {
        this.lastPingTick = tick;
        result.pings.push({ seat: this.init.seat, x: raw.x, y: raw.y, kind: typeof raw.kind === "string" ? raw.kind.slice(0, 24) : "ping" });
      }
    }
    for (const raw of says) {
      const reason = this.control.gate({ type: "say" }, view);
      if (reason !== null) block("say", reason);
      else if (typeof raw !== "string" || tick - this.lastSayTick < second) block("say", "tooMany");
      else {
        this.lastSayTick = tick;
        result.messages.push({ seat: this.init.seat, text: raw.slice(0, MAX_SAY_CHARS) });
      }
    }
    const drawn = readDraws(out.d, tick, this.init.tickRate);
    result.draws = drawn.ops;
    if (drawn.malformed > 0) block("draw", "malformed");
    if (drawn.tooMany > 0) block("draw", "tooMany");
    return result;
  }
}

function must(result: CallResult, what: string): string {
  if (!result.ok) throw new Error(`${what}: ${result.message}`);
  return result.value;
}

function stripStepBuild(step: CatalogueStep): Omit<CatalogueStep, "build"> {
  const { build: _build, ...summary } = step;
  return summary;
}

/**
 * A Lua table without entries does not say whether it is a list or a map; the script's side writes it as a
 * list. The one place of a build where an empty map is meant is `augments`.
 */
function fixBuild(build: unknown): unknown {
  if (typeof build !== "object" || build === null) return build;
  const b = build as { augments?: unknown; programs?: unknown };
  if (Array.isArray(b.augments) && b.augments.length === 0) b.augments = {};
  if (b.augments === undefined) b.augments = {};
  if (b.programs === undefined) b.programs = [];
  return b;
}

const MOBILITY_CAST_BLOCKS = new Set([
  "mob.dash",
  "mob.blink",
  "mob.leap",
  "mob.teleport",
  "mob.grapple",
  "mob.return",
  "mob.swap",
  "mob.portal",
  "mob.carry_ally",
]);

function nodeHasMobility(raw: unknown): boolean {
  if (!raw || typeof raw !== "object") return false;
  if (Array.isArray(raw)) {
    for (let i = 0; i < raw.length; i++) if (nodeHasMobility(raw[i])) return true;
    return false;
  }
  const obj = raw as Record<string, unknown>;
  if (typeof obj.block === "string" && MOBILITY_CAST_BLOCKS.has(obj.block)) return true;
  for (const k of Object.keys(obj)) {
    if (k === "block") continue;
    if (nodeHasMobility(obj[k])) return true;
  }
  return false;
}

function makeGateView(view: PlayerView): GateView {
  let mobilityIds: Set<string> | null = null;
  let channelWindupIds: Set<string> | null = null;
  const ensureMaps = (): void => {
    if (mobilityIds !== null) return;
    mobilityIds = new Set<string>();
    channelWindupIds = new Set<string>();
    const ownPlayer = view.players.find((p) => p.seat === view.seat);
    if (ownPlayer) {
      for (const prog of ownPlayer.build.programs) {
        if (nodeHasMobility(prog.root)) mobilityIds.add(prog.id);
        const root = prog.root as Record<string, unknown>;
        if (root.block === "act.channel" || (typeof root.castTime === "number" && root.castTime > 0)) {
          channelWindupIds.add(prog.id);
        }
      }
    }
    // Innate Uplink is a 3 s teleport channel to base.
    for (const ps of view.self.programs) {
      if (ps.id === "uplink") {
        mobilityIds.add(ps.id);
        channelWindupIds.add(ps.id);
      }
    }
  };
  return {
    tick: view.tick,
    self: view.self,
    find(handle: number) {
      for (const e of view.entities) if (e.id === handle) return e;
      for (const s of view.structures) if (s.id === handle) return s;
      return undefined;
    },
    isMobility(programId: string) {
      ensureMaps();
      return (mobilityIds as Set<string>).has(programId);
    },
    isChannelOrWindup(programId: string) {
      ensureMaps();
      return (channelWindupIds as Set<string>).has(programId);
    },
  };
}

/**
 * A fresh Lua state in its own WebAssembly instance, not yet running anything. Creating one is the only step
 * that is asynchronous (the instance has to be compiled); a runtime serves exactly one host.
 */
export class LuaRuntime {
  private vm: LuaVm | null;

  constructor(vm: LuaVm) {
    this.vm = vm;
  }

  /** Hands the state to a host; a second host cannot have it. */
  take(): LuaVm {
    const vm = this.vm;
    if (vm === null) throw new Error("this Lua runtime already runs a script; create a new one");
    this.vm = null;
    return vm;
  }
}

/** Creates the Lua state for one script. `wasmUri` tells a browser where to find wasmoon's glue.wasm. */
export async function createRuntime(options: { wasmUri?: string } = {}): Promise<LuaRuntime> {
  return new LuaRuntime(await LuaVm.create({ memoryBytes: DEFAULT_LIMITS.memoryBytes, wasmUri: options.wasmUri }));
}

/**
 * Starts a script on a runtime that was created before: locks the package, loads it and runs `on_start`.
 * Synchronous, so a match loop can start its scripts where it starts its other bots.
 */
export function startScriptHost(runtime: LuaRuntime, options: HostOptions): ScriptHost {
  return ScriptHost.start(runtime, options);
}

/** Creates a host in one step: a runtime, then the script on it. */
export async function createScriptHost(options: HostOptions): Promise<ScriptHost> {
  // Refuse a bad package before a runtime is made for it.
  const pkg = isLocked(options.package) ? options.package : lock(options.package, options.params);
  return ScriptHost.start(await createRuntime({ wasmUri: options.wasmUri }), { ...options, package: pkg });
}
