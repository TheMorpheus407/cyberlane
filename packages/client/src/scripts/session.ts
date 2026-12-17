// The script side of one match in the browser: the locked package's runtime in its worker, the hand's standing
// order next to it, and the small panel. The match view (game.ts) calls in at five places of its command path:
// a view arrived, a command was acknowledged or refused, the hand gave a command, X was pressed.
import type { AutomationLevelName, Command, MatchStart, PlayerView } from "@cyberlane/protocol";
import type { SwitchDomain } from "@cyberlane/script-host";
import type { HostApi } from "./center.ts";
import { HandOrder } from "./handOrder.ts";
import { ScriptChip } from "../game/hud/scriptChip.ts";
import { scriptChipModel } from "../game/hud/scriptChipModel.ts";
import type { LockedSelection } from "./library.ts";
import { median, ScriptRuntime } from "./runtime.ts";
import { ScriptOverlay } from "./overlayModel.ts";
import { ScriptKeys } from "./scriptKeys.ts";

/** What the match view offers the script side. */
export interface GameHooks {
  /** Sends a command of the script the way a hand's command goes (prediction, action gate, connection). Returns its number, or null. */
  submit(command: Command): number | null;
  /** Gives the hand's own earlier order again (after a script's shot). */
  resume(command: Command): void;
  toast(text: string): void;
  halted(text: string): void;
}

export interface Ready {
  api: HostApi | null;
  selection: LockedSelection | null;
  problem: string | null;
}

export class MatchScripts {
  readonly roomLevel: AutomationLevelName;
  /** The running script, once its host is loaded and it was not refused outright. */
  runtime: ScriptRuntime | null = null;
  /** The locked package (name, level, hash), or null: no script in this match. */
  selection: LockedSelection | null = null;
  /** Why the chosen package is not in this match (it could not be locked, or the host could not be loaded). */
  problem: string | null = null;
  /** The keys of the locked package's actions: they belong to the script for the whole match, running or not. */
  keys: ScriptKeys | null = null;
  /** What the script drew, for this player's eyes only; empty whenever the script does not run. */
  readonly overlay = new ScriptOverlay();
  private readonly match: MatchStart;
  private hooks: GameHooks | null = null;
  private panel: ScriptChip | null = null;
  private pauseKey = "";
  private haltReported = false;
  private hand: HandOrder | null = null;
  private latest: PlayerView | null = null;
  private disposed = false;
  private settled = false;
  /** The match has a winner. */
  private over = false;
  private dirty = true;
  private lastPanel = 0;

  constructor(match: MatchStart, roomLevel: AutomationLevelName, ready: Promise<Ready>) {
    this.match = match;
    this.roomLevel = roomLevel;
    void ready.then((r) => this.begin(r));
  }

  private begin(r: Ready): void {
    this.settled = true;
    this.problem = r.problem;
    this.selection = r.selection;
    this.dirty = true;
    if (this.disposed || !r.selection || !r.api) {
      this.refresh(true);
      return;
    }
    const api = r.api;
    const m = this.match;
    const sel = r.selection;
    this.keys = new ScriptKeys(sel.name, sel.package.manifest.keys, localStorage);
    const runtime = new ScriptRuntime({
      package: sel.package,
      ...(sel.params !== undefined ? { params: sel.params } : {}),
      hash: sel.hash,
      level: sel.level,
      roomLevel: this.roomLevel,
      init: { seat: m.seat, team: m.team, slot: m.seat % m.mode.teamSize, teamSize: m.mode.teamSize, tickRate: m.tickRate, windowTicks: m.windowTicks, map: m.map, balance: m.balance, mode: m.mode, pricing: m.pricing },
      // The match seed is the server's secret; the script's random numbers start somewhere else every match.
      seed: (Math.random() * 0x7fffffff) | 0,
      wasmUri: api.wasmUri,
      spawn: api.spawnWorker,
      createWorker: (port, options) => new api.ScriptWorker(port, options),
      sink: {
        submit: (command) => {
          const n = this.hooks?.submit(command) ?? null;
          if (n !== null) this.hand?.script(command, this.latest?.tick ?? 0);
          return n;
        },
      },
      now: () => performance.now(),
      onDraw: (ops) => this.overlay.apply(ops),
      onChange: () => {
        this.dirty = true;
      },
    });
    this.runtime = runtime;
    void runtime.start().then((state) => {
      if (state === "running" || state === "paused") this.hand = new HandOrder(m.tickRate, sel.level === "noMovement");
      this.refresh(true);
    });
    this.refresh(true);
  }

  /** The match view is there: the panel goes into it, and commands can flow. */
  attach(root: HTMLElement, hooks: GameHooks, pauseKey: string): void {
    this.hooks = hooks;
    this.pauseKey = pauseKey;
    this.panel = new ScriptChip(root, {
      togglePause: () => this.togglePause(),
      setSwitch: (domain, on) => this.setSwitch(domain, on),
    });
    this.refresh(true);
  }

  /** A view arrived from the server: the script gets it at once, before the page does anything else with it. */
  onView(view: PlayerView, arrivedMs: number): void {
    this.latest = view;
    this.runtime?.onView(view, arrivedMs);
  }

  /** After the page has taken the view in: the hand's order is given again if a script's shot has left. */
  afterView(view: PlayerView): void {
    if (this.runtime?.state !== "running" || view.winner !== null) this.overlay.clear();
    if (view.winner !== null) {
      // The match is decided: the script has nothing left to do. Its package stays locked until the player leaves.
      if (!this.over) {
        this.over = true;
        this.runtime?.dispose();
        this.refresh(true);
      }
      return;
    }
    const again = this.hand?.onView(view);
    if (again && this.runtime && !this.runtime.isPaused && this.runtime.state === "running") this.hooks?.resume(again);
    this.refresh(false);
  }

  /** The hand gave a command. */
  manual(command: Command): void {
    this.hand?.hand(command);
    this.runtime?.noteManual(command);
    // The hand's priority shows in the frame of the click, not with the next view.
    if (this.runtime) this.refresh(true);
  }

  /** A key went down: the script's action it stands for (handed to a running script), or null if it is none. */
  keyDown(code: string, shift: boolean): string | null {
    const action = this.keys?.actionOf(code, shift) ?? null;
    if (action !== null && this.runtime?.state === "running") {
      this.hand?.handOver();
      this.runtime.key(action, true);
    }
    return action;
  }

  keyUp(action: string): void {
    this.runtime?.key(action, false);
  }

  /** The hand cast an escape: its earlier attack order is over (handOrder.ts). */
  escaped(): void {
    this.hand?.escaped();
  }

  onAck(n: number, w: number): void {
    this.runtime?.onAck(n, w);
  }

  onRefused(n: number): void {
    this.runtime?.onRefused(n);
  }

  /** The confirmation belongs to the loaded script's state change. */
  togglePause(): void {
    const rt = this.runtime;
    if (this.over || !rt || (rt.state !== "running" && rt.state !== "paused")) return;
    this.hooks?.toast(rt.togglePause() ? "Script paused" : "Script resumed");
    this.refresh(true);
  }

  setSwitch(domain: SwitchDomain, on: boolean): void {
    this.runtime?.setSwitch(domain, on);
    this.refresh(true);
  }

  private refresh(force: boolean): void {
    if (!this.panel) return;
    const now = performance.now();
    // The hand's countdown moves with every view; everything else only when it changed.
    if (!force && !this.dirty && now - this.lastPanel < 200) return;
    this.dirty = false;
    this.lastPanel = now;
    const { panel, message } = scriptChipModel(this.runtime?.view() ?? null, this.over, this.haltReported, this.pauseKey);
    this.panel.draw(panel);
    if (message && this.hooks) {
      this.haltReported = true;
      this.hooks.halted(message);
    }
  }

  dismissPanel(): boolean {
    return this.panel?.dismiss() ?? false;
  }

  /** For the smoke run: state and measurements. */
  debug(): Record<string, unknown> {
    const v = this.runtime?.view() ?? null;
    const st = this.runtime?.stats;
    return {
      roomLevel: this.roomLevel,
      settled: this.settled,
      problem: this.problem,
      selection: this.selection ? { name: this.selection.name, level: this.selection.level, hash: this.selection.hash } : null,
      state: v?.state ?? null,
      reason: v?.reason ?? null,
      place: v?.place ?? null,
      paused: v?.paused ?? false,
      switches: v?.switches ?? null,
      hand: v?.hand ?? [],
      handSeconds: v?.handSeconds ?? 0,
      log: v?.log ?? [],
      standing: this.hand?.standing ?? null,
      stats: st
        ? {
            windows: st.windows,
            answers: st.answers,
            commands: st.commands,
            lateAnswers: st.lateAnswers,
            lateCommands: st.lateCommands,
            dropped: st.dropped,
            onTime: st.onTime,
            missed: st.missed,
            answerMsMedian: median(st.answerMs),
            answerMsMax: st.answerMs.length ? Math.max(...st.answerMs) : 0,
            roundTripMsMedian: median(st.roundTripMs),
            roundTripMsMax: st.roundTripMs.length ? Math.max(...st.roundTripMs) : 0,
            workerMsMedian: median(st.workerMs),
            workerMsMax: st.workerMs.length ? Math.max(...st.workerMs) : 0,
            instructionsLast: st.instructionsLast,
            instructionsPeak: st.instructionsPeak,
            memoryBytes: st.memoryBytes,
          }
        : null,
      panel: this.panel?.text() ?? null,
    };
  }

  dispose(): void {
    if (this.disposed) return;
    this.disposed = true;
    this.runtime?.dispose();
    this.overlay.clear();
    this.panel?.dispose();
    this.panel = null;
    this.hooks = null;
  }
}
