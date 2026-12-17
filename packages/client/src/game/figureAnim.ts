// Which clip an Operative's figure plays, and how clips blend (pure: no three.js, no DOM, so that tests run it in
// Node). The ten figures share one skeleton and the same 17 clips (art/models/operatives/operatives_table.json);
// the director turns what the unit does into weighted clip layers with their times, which figures.ts applies to the
// skeleton every frame (the same layer model as the figures' proof scene).
//
// Two kinds of input:
// - the state of the unit as drawn this frame (alive, ground speed, stunned, channelling, won), polled every frame;
// - one-shot triggers at the moment something starts: an attack (the clip's `fire` or `hit` marker lands on the
//   shot), a cast (the clip's `cast` marker lands when the wind-up ends), a hit (an additive flinch on the upper
//   body), a death, a respawn. For other units the triggers come from the view's events at render time; for the own
//   Operative they come from the client's prediction (the predicted shot, the release of a cast), so its figure
//   reacts in the frame of the input and the server's later event for the same action is not played again.

import type { HeroFaceExpression } from "./figureShader.ts";
import { fallFrame, gearPower } from "./vfxElimination.ts";

export const CLIPS = [
  "idle",
  "run",
  "attack_ranged",
  "attack_melee",
  "cast_point",
  "cast_line",
  "cast_cone",
  "cast_target",
  "cast_self",
  "channel",
  "dash",
  "hit",
  "stun",
  "death",
  "respawn",
  "uplink",
  "uplink_depart",
  "uplink_arrive",
  "victory",
] as const;
export type ClipName = (typeof CLIPS)[number];

export interface ClipSpec {
  duration: number;
  loop: boolean;
  markers: Record<string, number | number[]>;
}
export type ClipTable = Record<ClipName, ClipSpec>;

/** The shared clip table with one figure's own clip lengths in place (markers and loop flags stay shared). */
export function withClipDurations(clips: ClipTable, durations: Partial<Record<ClipName, number>> | undefined): ClipTable {
  if (!durations) return clips;
  const out = { ...clips };
  for (const name of CLIPS) {
    const d = durations[name];
    if (typeof d === "number" && d > 0) out[name] = { ...clips[name], duration: d };
  }
  return out;
}

export type CastClip = "cast_point" | "cast_line" | "cast_cone" | "cast_target" | "cast_self";
export type AttackClip = "attack_ranged" | "attack_melee";
export type FaceExpression = "smirk" | "focus" | "happy" | "startled";

/** What the unit does this frame, as drawn. */
export interface FigureState {
  alive: boolean;
  /** Ground speed of the drawn unit this frame, metres per second. */
  speed: number;
  /** Stunned or knocked up (cannot act). */
  stunned: boolean;
  /** A channel in progress; "uplink" for a Program that takes its owner home. */
  channel: "channel" | "uplink" | null;
  /** 0..1 progress of an active Uplink channel (from rules duration); drives channel gesture acceleration. */
  uplinkProgress?: number;
  /** 0..1 final anticipation ramp before Uplink teleport; transitions smoothly into `uplink_depart`. */
  uplinkAnticipation?: number;
  /** The match is over and the unit's team won. */
  victory: boolean;
}

export interface Layer {
  clip: ClipName | string;
  /** Clip time in seconds (already wrapped for loops and clamped for one-shots). */
  time: number;
  weight: number;
  /** The upper-body flinch of `hit`, added on top of the base layers. */
  additive?: boolean;
}

/** Per-figure parameters for pre-launch dash anticipation coil and leap/slide handoff. */
export interface DashAnticipationConfig {
  /** Extra clip time past `go` (s) that anticipation may creep into while waiting past `launchAt`. */
  creepMax?: number;
  /** Playback rate during the post-`launchAt` creep (0 holds strictly at `go`). */
  creepRate?: number;
  /** Minimum span (s) for the initial `0 -> go` coil ramp. */
  minCoilSpan?: number;
  /** If true, fast-travel release starts directly at `go` instead of resuming from current coil time. */
  startAtGoOnLaunch?: boolean;
  /** If true, holds the `go -> land` airborne arc even if smoothed speed dips below `dashSpeed`. */
  holdLeapToLand?: boolean;
  /** Timeout past `launchAt` (s) before ending wait if fast dash travel never arrives. */
  waitTimeout?: number;
  /** Optional timeout past `launchAt` (s) when the unit is already moving slowly without dashing. */
  movingTimeout?: number | null;
  /** If true, waiting timeout enters landing recovery; if false, cancels dash directly to base state. */
  recoverOnTimeout?: boolean;
}

/** HALO dash anticipation: coils 0..go across wind-up, creeps up to go+0.06 at 0.22x until fast slide begins. */
export const HALO_DASH_ANTICIPATION: Readonly<Required<DashAnticipationConfig>> = {
  creepMax: 0.06,
  creepRate: 0.22,
  minCoilSpan: 0.08,
  startAtGoOnLaunch: false,
  holdLeapToLand: false,
  waitTimeout: 0.45,
  movingTimeout: 0.15,
  recoverOnTimeout: true,
};

/** OMA dash anticipation: holds crouch-coil 0..go until launch, then guarantees the full go..land leaping stride. */
export const OMA_DASH_ANTICIPATION: Readonly<Required<DashAnticipationConfig>> = {
  creepMax: 0,
  creepRate: 0,
  minCoilSpan: 0.02,
  startAtGoOnLaunch: true,
  holdLeapToLand: true,
  waitTimeout: 0.22,
  movingTimeout: null,
  recoverOnTimeout: false,
};

type ResolvedDashAnticipation = Readonly<Required<DashAnticipationConfig>>;

function resolveDashAnticipation(opt: boolean | DashAnticipationConfig | undefined): ResolvedDashAnticipation | null {
  if (!opt) return null;
  if (opt === true) return HALO_DASH_ANTICIPATION;
  return {
    creepMax: opt.creepMax ?? 0,
    creepRate: opt.creepRate ?? 0,
    minCoilSpan: opt.minCoilSpan ?? 0.02,
    startAtGoOnLaunch: opt.startAtGoOnLaunch ?? false,
    holdLeapToLand: opt.holdLeapToLand ?? false,
    waitTimeout: opt.waitTimeout ?? 0.3,
    movingTimeout: opt.movingTimeout ?? null,
    recoverOnTimeout: opt.recoverOnTimeout ?? false,
  };
}

export interface DirectorOptions {
  /** Ground speed at which the figure's run clip plants its feet (operatives_table.json `runSpeed`). */
  runSpeed: number;
  /** Highest time scale of the run clip; above it the feet slide (short-legged figures at full speed). */
  maxRunScale?: number;
  /** Speed above which the unit counts as walking. */
  walkThreshold?: number;
  /** Speed above which (and below `teleportSpeed`) the unit counts as dashing. */
  dashSpeed?: number;
  /** Faster than this in one frame is a jump (blink, respawn, correction), not a dash. */
  teleportSpeed?: number;
  /** Optional per-figure combo variants for basic attacks (e.g. attack_ranged -> [attack_ranged, attack_ranged_2, attack_ranged_3]). */
  attackVariants?: Partial<Record<AttackClip, readonly string[]>>;
  /** Optional per-figure basic-attack marker overrides (seconds into the clip). */
  attackMarkers?: Partial<Record<AttackClip, number>>;
  /** Optional per-clip duration overrides (seconds) when a figure's GLB clip differs from the shared table. */
  attackDurations?: Readonly<Record<string, number>>;
  /** Pre-launch dash anticipation config (`true` selects HALO's preset; omit/false keeps immediate dash timing). */
  dashAnticipate?: boolean | DashAnticipationConfig;
}

/** Cross-fade times into a clip, seconds. */
const FADE_IN: Record<ClipName, number> = {
  idle: 0.2,
  run: 0.15,
  attack_ranged: 0.05,
  attack_melee: 0.05,
  cast_point: 0.05,
  cast_line: 0.05,
  cast_cone: 0.05,
  cast_target: 0.05,
  cast_self: 0.06,
  channel: 0.18,
  dash: 0.04,
  hit: 0.05,
  stun: 0.08,
  death: 0.1,
  respawn: 0,
  uplink: 0.16,
  uplink_depart: 0.08,
  uplink_arrive: 0.04,
  victory: 0.25,
};
/** Weight of the additive flinch on top of whatever plays. */
export const HIT_WEIGHT = 0.96;
/** How far ahead of its marker an immediate attack starts so the release hits at full pose without delaying the shot. */
const ATTACK_LEAD = 0.03;
/** Maximum lead-in time for a foreseen repeated-attack wind-up coil (multi-frame readable whip arc). */
const PREP_MAX_LEAD = 0.22;
/** A wind-up longer than the clip's lead-in is played slower, down to this rate; never faster than real time. */
const MIN_WINDUP_RATE = 0.35;

interface OneShot {
  clip: ClipName;
  /** Resolved GLB clip name (supports combo variants like `attack_ranged_2` while keeping `clip` canonical). */
  playClip: string;
  /** Stable track identity so retiming a prepped wind-up never restarts cross-fades. */
  key: string;
  /** Time (seconds, the director's clock) at which the clip's own time is `t0`. */
  start: number;
  t0: number;
  /** Lead-in rate until `markAt`, then 1. */
  rate: number;
  /** Director time at which the clip reaches its marker. */
  markAt: number;
  mark: number;
  /** Director time at which the one-shot is over (end of the clip). */
  end: number;
  /** Own predicted action (for the stats and the take-back). */
  predicted: boolean;
  /** True while playing a foreseen pre-release wind-up coil before `attack()` lands. */
  prepped?: boolean;
}

interface Track {
  clip: ClipName;
  playClip: string;
  weight: number;
  /** Weight change per second (positive while fading in, negative while fading out). */
  fade: number;
  time: (now: number) => number;
}

function wrap(t: number, d: number): number {
  return d > 0 ? ((t % d) + d) % d : 0;
}

/** The clip a cast plays, from the Program's aim shape (programs/model.ts `CastShape.kind`). */
export function castClipFor(shape: string, aim: string): CastClip | "dash" {
  switch (shape) {
    case "line":
      return "cast_line";
    case "cone":
      return "cast_cone";
    case "circle":
      return "cast_point";
    case "target":
      return "cast_target";
    case "move":
      return "dash";
    case "nova":
    case "self":
      return "cast_self";
    default:
      if (aim === "enemy" || aim === "ally") return "cast_target";
      return aim === "point" ? "cast_point" : "cast_self";
  }
}

/** Ranged attack, or the melee strike when the target stands within reach of a hand (edge to edge). */
export function attackClipFor(distance: number, attackerRadius: number, targetRadius: number): AttackClip {
  return distance - attackerRadius - targetRadius <= 1.2 ? "attack_melee" : "attack_ranged";
}

function markerOf(spec: ClipSpec, name: string, fallback: number): number {
  const m = spec.markers[name];
  if (typeof m === "number") return m;
  if (Array.isArray(m) && typeof m[0] === "number") return m[0];
  return fallback;
}

export class ClipDirector {
  private readonly clips: ClipTable;
  private readonly runSpeed: number;
  private readonly maxRunScale: number;
  private readonly walkThreshold: number;
  private readonly dashSpeed: number;
  private readonly teleportSpeed: number;
  private readonly attackVariants: Partial<Record<AttackClip, readonly string[]>>;
  private readonly attackMarkers: Partial<Record<AttackClip, number>>;
  private readonly attackDurations: Readonly<Record<string, number>>;
  private readonly dashAnticipate: ResolvedDashAnticipation | null;
  private readonly comboCursor: Record<AttackClip, number> = { attack_ranged: 0, attack_melee: 0 };
  private lastAttackAt: Record<AttackClip, number> = { attack_ranged: -Infinity, attack_melee: -Infinity };
  /** Combo index (0, 1, 2, ...) of the most recent attack (used by attack VFX to match combo sweep direction). */
  lastAttackVariant = 0;
  private tracks: Track[] = [];
  private current: ClipName | null = null;
  private currentKey = "";
  private runPhase = 0;
  private uplinkPhase = 0;
  /** Furthest anticipation of the running Uplink channel (0 outside one). */
  private uplinkDeparture = 0;
  private lastNow: number | null = null;
  private action: OneShot | null = null;
  private dashStart: number | null = null;
  private dashKey: string | null = null;
  private dashSlowSince: number | null = null;
  private dashHoldUntil: number | null = null;
  private dashPrep: { coilStart: number; launchAt: number; cfg: ResolvedDashAnticipation } | null = null;
  private deathAt: number | null = null;
  private respawnAt: number | null = null;
  private uplinkArriveAt: number | null = null;
  private victoryAt: number | null = null;
  private hitHold = 0;
  private heavyHit = false;
  private hitAt = -Infinity;
  /** The base clip chosen in the last update (tests and the smoke run read it). */
  chosen: ClipName = "idle";
  /** Counters for the smoke run's report. */
  readonly stats = { attacks: 0, casts: 0, hits: 0, deaths: 0, respawns: 0, dashes: 0, takenBack: 0 };

  constructor(clips: ClipTable, opts: DirectorOptions) {
    this.clips = clips;
    this.runSpeed = Math.max(0.5, opts.runSpeed);
    this.maxRunScale = opts.maxRunScale ?? 2.6;
    this.walkThreshold = opts.walkThreshold ?? 0.35;
    this.dashSpeed = opts.dashSpeed ?? 11;
    this.teleportSpeed = opts.teleportSpeed ?? 45;
    this.attackVariants = opts.attackVariants ?? {};
    this.attackMarkers = opts.attackMarkers ?? {};
    this.attackDurations = opts.attackDurations ?? {};
    this.dashAnticipate = resolveDashAnticipation(opts.dashAnticipate);
  }

  private clearDash(): void {
    this.dashStart = null;
    this.dashKey = null;
    this.dashSlowSince = null;
    this.dashHoldUntil = null;
    this.dashPrep = null;
  }

  private dashCoilTime(
    t: number,
    go: number,
    prep: { coilStart: number; launchAt: number; cfg: ResolvedDashAnticipation },
  ): number {
    const span = Math.max(prep.cfg.minCoilSpan, prep.launchAt - prep.coilStart);
    if (t <= prep.launchAt || prep.cfg.creepRate <= 0 || prep.cfg.creepMax <= 0) {
      return go * Math.max(0, Math.min(1, (t - prep.coilStart) / span));
    }
    return Math.min(go + prep.cfg.creepMax, go + (t - prep.launchAt) * prep.cfg.creepRate);
  }

  private attackMarkerOf(clip: AttackClip): number {
    const override = this.attackMarkers[clip];
    if (typeof override === "number" && override > 0) return override;
    return markerOf(this.clips[clip], clip === "attack_ranged" ? "fire" : "hit", 0.2);
  }

  private clipDurationOf(clip: ClipName, playClip: string): number {
    const override = this.attackDurations[playClip];
    if (typeof override === "number" && override > 0) return override;
    return this.clips[clip].duration;
  }

  /** Picks the next attack variant clip in sequence so repeated attacks never look like an identical loop. */
  private pickAttackVariant(now: number, clip: AttackClip, advance: boolean): string {
    const list = this.attackVariants[clip];
    if (!list || list.length <= 1) {
      this.lastAttackVariant = 0;
      return clip;
    }
    const comboReset = now - this.lastAttackAt[clip] > 1.85;
    const idx = comboReset ? 0 : this.comboCursor[clip] % list.length;
    this.lastAttackVariant = idx;
    if (advance) {
      this.comboCursor[clip] = (idx + 1) % list.length;
      this.lastAttackAt[clip] = now;
    }
    return list[idx] ?? clip;
  }

  get preparedAttackMarker(): number | null {
    return this.action?.prepped ? this.action.markAt : null;
  }

  /**
   * Pre-coils an attack wind-up when the client can already foresee a repeated shot `readyIn` seconds ahead
   * (up to PREP_MAX_LEAD). Never delays the shot; when `attack()` lands at release, the clip seamlessly crosses
   * its `fire`/`hit` marker at full silhouette pose.
   */
  prepAttack(now: number, clip: AttackClip, readyIn: number): void {
    if (this.deathAt !== null) return;
    if (readyIn <= ATTACK_LEAD || readyIn > PREP_MAX_LEAD) return;
    if (this.action?.prepped && this.action.clip === clip) return;
    // Do not interrupt an active cast or an attack whose release hold is still playing.
    if (this.action && now < this.action.markAt + 0.14) return;
    const mark = this.attackMarkerOf(clip);
    const rate = mark / readyIn;
    const playClip = this.pickAttackVariant(now, clip, false);
    const dur = this.clipDurationOf(clip, playClip);
    this.action = {
      clip,
      playClip,
      key: `${playClip}@${now}`,
      start: now,
      t0: 0,
      rate: Math.max(0.5, Math.min(2.2, rate)),
      markAt: now + readyIn,
      mark,
      end: now + readyIn + Math.max(0.05, dur - mark),
      predicted: true,
      prepped: true,
    };
  }

  /**
   * Smoothly retimes an already-prepped attack wind-up onto an updated target strike/release time without
   * restarting the clip or jumping backwards. Starts a fresh pre-coil if none is active yet.
   */
  retimePrepAttack(now: number, clip: AttackClip, readyIn: number): void {
    if (this.deathAt !== null || readyIn <= 0) return;
    const a = this.action;
    if (!a?.prepped || a.clip !== clip) {
      this.prepAttack(now, clip, readyIn);
      return;
    }
    const curT = now < a.start ? a.t0 : now < a.markAt ? Math.min(a.mark, a.t0 + (now - a.start) * a.rate) : a.mark;
    const remClip = Math.max(0, a.mark - curT);
    const remSec = Math.max(0.001, readyIn);
    const dur = this.clipDurationOf(clip, a.playClip);
    a.start = now;
    a.t0 = curT;
    a.rate = remClip <= 1e-4 ? 0 : Math.max(0.25, Math.min(3.0, remClip / remSec));
    a.markAt = now + readyIn;
    a.end = now + readyIn + Math.max(0.05, dur - a.mark);
  }

  /** Cancels an active pre-release wind-up coil if the pending attack is aborted or withdrawn. */
  cancelPrepAttack(): void {
    if (this.action?.prepped) this.action = null;
  }

  /**
   * An attack: the clip's marker (`fire` for the ranged attack, `hit` for the strike) lands at `now`, which is
   * when the shot leaves on screen. Immediate shots snap straight into release; a pre-coiled attack transitions
   * cleanly through its marker so the release pose holds at full weight.
   */
  attack(now: number, clip: AttackClip, predicted = false): void {
    if (this.deathAt !== null) return;
    const mark = this.attackMarkerOf(clip);
    if (this.action?.prepped && this.action.clip === clip && Math.abs(this.action.markAt - now) < 0.08) {
      this.pickAttackVariant(now, clip, true);
      const dur = this.clipDurationOf(clip, this.action.playClip);
      this.action.markAt = now;
      this.action.end = now + Math.max(0.05, dur - mark);
      this.action.predicted = predicted;
      this.action.prepped = false;
      this.stats.attacks++;
      return;
    }
    const playClip = this.pickAttackVariant(now, clip, true);
    const dur = this.clipDurationOf(clip, playClip);
    const t0 = Math.max(0, mark - ATTACK_LEAD);
    this.action = {
      clip,
      playClip,
      key: `${playClip}@${now}`,
      start: now,
      t0,
      rate: 1,
      markAt: now + (mark - t0),
      mark,
      end: now + (dur - t0),
      predicted,
    };
    this.stats.attacks++;
  }

  /**
   * A cast whose effect comes `windup` seconds from `now` (0 for an instant cast): the clip's `cast` marker lands
   * then. A wind-up longer than the clip's lead-in plays the lead-in slower (never below MIN_WINDUP_RATE, then the
   * clip waits at its start); a shorter one starts the clip part-way.
   */
  cast(now: number, clip: CastClip, windup: number, predicted = false): void {
    if (this.deathAt !== null) return;
    const spec = this.clips[clip];
    const mark = markerOf(spec, "cast", spec.duration * 0.4);
    const w = Math.max(0, windup);
    let t0 = 0;
    let rate = 1;
    let start = now;
    if (w <= mark) {
      t0 = mark - w;
    } else {
      rate = Math.max(MIN_WINDUP_RATE, mark / w);
      // At the lowest rate the clip would reach its marker too early: it waits at its first frame.
      start = now + (w - mark / rate);
    }
    this.action = { clip, playClip: clip, key: `${clip}@${start}`, start, t0, rate, markAt: now + w, mark, end: now + w + (spec.duration - mark), predicted };
    this.stats.casts++;
  }

  /**
   * Continuously retimes an active cast wind-up so its `cast` marker lands at `now + remaining`
   * without restarting cross-fades or stepping backwards (used by OMA's render-tick cast sync).
   */
  retimeCast(now: number, clip: CastClip, remaining: number, predicted = true): void {
    if (this.deathAt !== null) return;
    // A cast starting right after a dash takes immediate priority over lingering dash landing recovery.
    this.clearDash();
    const spec = this.clips[clip];
    const mark = markerOf(spec, "cast", spec.duration * 0.4);
    const rem = Math.max(0, remaining);
    const a = this.action;
    if (!a || a.clip !== clip || !a.predicted) {
      if (rem <= 0.004) {
        this.action = {
          clip,
          playClip: clip,
          key: `${clip}@${now}`,
          start: now,
          t0: mark,
          rate: 1,
          markAt: now,
          mark,
          end: now + Math.max(0.05, spec.duration - mark),
          predicted,
        };
      } else {
        const rate = Math.max(0.25, Math.min(2.6, mark / rem));
        const t0 = rem < mark / rate ? Math.max(0, mark - rem * rate) : 0;
        const start = now + Math.max(0, rem - (mark - t0) / rate);
        this.action = {
          clip,
          playClip: clip,
          key: `${clip}@${now}`,
          start,
          t0,
          rate,
          markAt: now + rem,
          mark,
          end: now + rem + Math.max(0.05, spec.duration - mark),
          predicted,
        };
      }
      this.stats.casts++;
      return;
    }
    const curT = now < a.start ? a.t0 : now < a.markAt ? Math.min(a.mark, a.t0 + (now - a.start) * a.rate) : a.mark;
    if (rem <= 0.004) {
      a.start = now;
      a.t0 = mark;
      a.rate = 1;
      a.markAt = now;
      a.end = now + Math.max(0.05, spec.duration - mark);
      return;
    }
    const remClip = Math.max(0, mark - curT);
    a.start = now;
    a.t0 = curT;
    a.rate = remClip <= 1e-4 ? 0 : Math.max(0.25, Math.min(3.0, remClip / rem));
    a.markAt = now + rem;
    a.end = now + rem + Math.max(0.05, spec.duration - mark);
  }

  /**
   * Holds a smooth pre-launch dash coil (`0 -> go`) across `remaining` seconds until actual high-speed
   * dash travel starts on screen, preventing premature expiry into frozen `idle`.
   */
  retimeDash(now: number, remaining: number): void {
    if (this.deathAt !== null) return;
    const rem = Math.max(0, remaining);
    const cfg = this.dashAnticipate ?? OMA_DASH_ANTICIPATION;
    if (this.dashStart === null) {
      this.dashStart = now;
      this.dashKey = `dash@${now}`;
      this.dashSlowSince = null;
      this.dashHoldUntil = null;
      this.dashPrep = { coilStart: now, launchAt: now + rem, cfg };
      this.stats.dashes++;
      return;
    }
    if (this.dashPrep !== null) {
      this.dashPrep.launchAt = now + rem;
    }
  }

  /** A predicted own action that the server or the core refused: back to the base state at once. */
  takeBack(now: number): void {
    let cancelled = false;
    if (this.dashPrep !== null) {
      this.clearDash();
      cancelled = true;
    }
    if (this.action?.predicted && this.action.clip.startsWith("cast") && now < this.action.end) {
      this.action = null;
      cancelled = true;
    }
    if (cancelled) this.stats.takenBack++;
  }

  /** A dash, leap or blink announced by a Program (the speed rule catches the others). */
  dash(now: number): void {
    if (this.deathAt !== null) return;
    if (this.dashAnticipate && this.lastNow !== null && now > this.lastNow + 0.01) {
      this.dashStart = this.lastNow;
      this.dashKey = `dash@${this.lastNow}`;
      this.dashSlowSince = null;
      this.dashHoldUntil = null;
      this.dashPrep = { coilStart: this.lastNow, launchAt: now, cfg: this.dashAnticipate };
      this.stats.dashes++;
      return;
    }
    this.clearDash();
    this.dashStart = now - markerOf(this.clips.dash, "go", 0.06);
    this.dashKey = `dash@${this.dashStart}`;
    this.stats.dashes++;
  }

  private flashAt = -10;

  /** A hit taken: the upper-body flinch (throttled to 0.22 s, or heavy override) plus instant emissive hit flash. */
  hit(now: number, heavy = false, hold = 0): void {
    if (this.deathAt !== null) return;
    this.flashAt = now;
    if (now - this.hitAt < 0.22 && (!heavy || this.heavyHit)) return;
    this.hitAt = now;
    this.hitHold = hold;
    this.heavyHit = heavy;
    this.stats.hits++;
  }

  /** Snappy 0..1 emissive hit-flash envelope right after taking damage (155 ms decay). */
  hitFlash(now: number): number {
    const dt = now - this.flashAt;
    if (dt < 0 || dt >= 0.155) return 0;
    const t = 1 - dt / 0.155;
    return t * t;
  }

  /** Immediate 0..1 physical recoil envelope (fast 28 ms snap-back, 210 ms elastic recovery) on taking a hit. */
  hitRecoil(now: number): number {
    const dt = now - this.flashAt;
    if (dt < 0 || dt >= 0.22) return 0;
    if (dt < 0.028) return 0.45 + 0.55 * (dt / 0.028);
    const t = 1 - (dt - 0.028) / (0.22 - 0.028);
    return t * t;
  }

  death(now: number): void {
    if (this.deathAt !== null) return;
    this.deathAt = now;
    this.action = null;
    this.clearDash();
    this.stats.deaths++;
  }

  respawn(now: number): void {
    if (this.respawnAt !== null && now - this.respawnAt < 1) return;
    this.deathAt = null;
    this.respawnAt = now;
    this.uplinkArriveAt = null;
    this.action = null;
    this.stats.respawns++;
  }

  /** Plays the base re-entry pad landing pose after completing an Uplink teleport. */
  uplinkArrive(now: number): void {
    if (this.deathAt !== null) return;
    this.uplinkArriveAt = now;
    this.action = null;
    this.clearDash();
  }

  /** Seconds the death clip takes. */
  get deathSeconds(): number {
    return this.clips.death.duration;
  }

  /** Led brightness: off while lying dead, coming back while getting up (as in the proof scene). */
  ledPower(now: number): number {
    if (this.deathAt !== null) return gearPower(now - this.deathAt);
    if (this.respawnAt !== null && now - this.respawnAt < this.clips.respawn.duration) return smooth(now - this.respawnAt, 0, 0.6);
    return 1;
  }

  /** Facial expression driven by live combat & idle state (plus periodic natural idle blink). */
  expression(now: number): FaceExpression | HeroFaceExpression {
    if (this.deathAt !== null || this.chosen === "stun") return "startled";
    const sinceHit = now - this.hitAt;
    if (sinceHit >= 0 && sinceHit < this.clips.hit.duration * 0.78) return "startled";
    if (this.chosen === "victory" || this.chosen === "uplink_arrive" || this.chosen === "dash") return "happy";
    if (
      this.chosen === "attack_ranged" ||
      this.chosen === "attack_melee" ||
      this.chosen.startsWith("cast_") ||
      this.chosen === "uplink_depart"
    ) {
      return "focus";
    }
    // Natural periodic blink during idle / run / uplink (brief 110 ms gentle closed-eye blink every ~4.3 s).
    const blinkCycle = ((now % 4.3) + 4.3) % 4.3;
    if (blinkCycle > 4.19) return "blink";
    return "smirk";
  }

  /** The base clip for this frame and the time function it plays with. */
  private choose(now: number, s: FigureState, dt: number): { clip: ClipName; playClip?: string; key: string; time: (t: number) => number } {
    const c = this.clips;
    // A jump (teleport, respawn, a large correction) covers ground without a step: it is not locomotion.
    const moving = s.speed > this.walkThreshold && s.speed < this.teleportSpeed;
    // Dashes: fast travel that is not a jump. The clip holds its "land" pose while the unit is still fast.
    const fast = s.alive && s.speed > this.dashSpeed && s.speed < this.teleportSpeed;
    const go = markerOf(c.dash, "go", 0.06);
    const land = markerOf(c.dash, "land", 0.3);
    if (fast && this.dashPrep !== null) {
      // High-speed dash travel started: release smoothly from anticipation coil into the slide/leap without restarting tracks.
      const resumeT = this.dashPrep.cfg.startAtGoOnLaunch ? go : this.dashCoilTime(now, go, this.dashPrep);
      this.dashStart = now - resumeT;
      this.dashHoldUntil = this.dashPrep.cfg.holdLeapToLand ? now + Math.max(0.05, land - go) : null;
      this.dashPrep = null;
      this.dashSlowSince = null;
    } else if (fast && this.dashStart === null) {
      this.dashStart = now - go;
      this.dashKey = `dash@${this.dashStart}`;
      this.dashHoldUntil = null;
      this.stats.dashes++;
    }
    if (this.dashStart !== null) {
      if (this.dashPrep !== null) {
        const p = this.dashPrep;
        if (!s.alive) {
          this.clearDash();
        } else {
          const timedOut = (p.cfg.movingTimeout !== null && moving && now > p.launchAt + p.cfg.movingTimeout)
            || now > p.launchAt + p.cfg.waitTimeout;
          if (timedOut) {
            if (p.cfg.recoverOnTimeout && !moving) {
              this.dashPrep = null;
              this.dashSlowSince = now;
            } else {
              this.clearDash();
            }
          }
        }
      } else {
        const holdingLeap = this.dashHoldUntil !== null && now < this.dashHoldUntil;
        if (fast || holdingLeap) {
          this.dashSlowSince = null;
        } else {
          this.dashHoldUntil = null;
          if (this.dashSlowSince === null) this.dashSlowSince = now;
        }
        const over = this.dashSlowSince !== null && (moving || now - this.dashSlowSince > c.dash.duration - land);
        if (over || !s.alive) this.clearDash();
      }
    }
    // Seen dead without a death event: lying already. Seen alive long after a death without a respawn event: up.
    if (!s.alive && this.deathAt === null) this.deathAt = now - c.death.duration;
    if (s.alive && this.deathAt !== null && now - this.deathAt > c.death.duration + 1) this.deathAt = null;
    if (this.deathAt !== null) {
      const at = this.deathAt;
      const down = markerOf(c.death, "down", c.death.duration);
      return { clip: "death", key: `death@${at}`, time: (t) => {
        const pose = fallFrame(t - at);
        return down * pose.fall + (c.death.duration - down) * pose.settle;
      } };
    }
    if (this.respawnAt !== null && now - this.respawnAt < c.respawn.duration && !moving) {
      const at = this.respawnAt;
      return { clip: "respawn", key: `respawn@${at}`, time: (t) => Math.min(c.respawn.duration, t - at) };
    }
    if (this.respawnAt !== null && (moving || now - this.respawnAt >= c.respawn.duration)) this.respawnAt = null;
    if (this.uplinkArriveAt !== null) {
      const elapsed = now - this.uplinkArriveAt;
      const land = markerOf(c.uplink_arrive, "land", 0.14);
      // Walking off cuts recovery once the landing cushion has registered so movement stays responsive.
      if (elapsed >= c.uplink_arrive.duration || (moving && elapsed > land + 0.08)) {
        this.uplinkArriveAt = null;
      } else {
        const at = this.uplinkArriveAt;
        return { clip: "uplink_arrive", key: `uplink_arrive@${at}`, time: (t) => Math.min(c.uplink_arrive.duration, Math.max(0, t - at)) };
      }
    }
    if (s.victory) {
      this.victoryAt ??= now;
      const at = this.victoryAt;
      return { clip: "victory", key: "victory", time: (t) => Math.min(c.victory.duration, t - at) };
    }
    this.victoryAt = null;
    if (s.stunned) {
      this.action = null;
      return { clip: "stun", key: "stun", time: (t) => wrap(t, c.stun.duration) };
    }
    if (this.dashStart !== null) {
      const at = this.dashStart;
      const slow = this.dashSlowSince;
      const key = this.dashKey ?? `dash@${at}`;
      if (this.dashPrep !== null) {
        const prep = { ...this.dashPrep };
        return {
          clip: "dash",
          key,
          time: (t) => this.dashCoilTime(t, go, prep),
        };
      }
      // While fast (or completing the guaranteed leap arc): up to the landing pose; once slow: recovery from landing on.
      return {
        clip: "dash",
        key,
        time: (t) => (slow === null ? Math.min(land, t - at) : Math.min(c.dash.duration, land + (t - slow))),
      };
    }
    if (s.channel) {
      if (s.channel === "uplink") {
        // The anticipation is estimated from the server's ticks and wavers by a frame: a departure that has
        // begun does not fall back into the channel loop or run backwards.
        const ant = Math.max(this.uplinkDeparture, s.uplinkAnticipation ?? 0);
        this.uplinkDeparture = ant;
        if (ant > 0.01) {
          const tDepart = Math.min(c.uplink_depart.duration - 1e-4, Math.max(0, ant) * c.uplink_depart.duration);
          return { clip: "uplink_depart", key: "uplink_depart", time: () => tDepart };
        }
        const rate = 1 + 0.55 * Math.max(0, Math.min(1, s.uplinkProgress ?? 0));
        this.uplinkPhase = wrap(this.uplinkPhase + dt * rate, c.uplink.duration);
        const phase = this.uplinkPhase;
        return { clip: "uplink", key: "uplink", time: () => phase };
      }
      return { clip: "channel", key: "channel", time: (t) => wrap(t, c.channel.duration) };
    }
    this.uplinkPhase = 0;
    this.uplinkDeparture = 0;
    const a = this.action;
    if (a && now < a.end) {
      // Walking off cuts a one-shot once its release hold has registered (keeps orb-walking crisp while preserving the strike silhouette).
      if (moving && now > a.markAt + 0.11) this.action = null;
      else {
        const { start, t0, rate, markAt, mark, prepped } = a;
        const dur = this.clipDurationOf(a.clip, a.playClip);
        return {
          clip: a.clip,
          playClip: a.playClip,
          key: a.key,
          time: (t) => (t < start ? t0 : (prepped || t < markAt) ? Math.min(mark, t0 + (t - start) * rate) : Math.min(dur, mark + (t - markAt))),
        };
      }
    } else if (a) {
      this.action = null;
    }
    if (moving) {
      const scale = Math.min(this.maxRunScale, s.speed / this.runSpeed);
      this.runPhase = wrap(this.runPhase + dt * scale, c.run.duration);
      const phase = this.runPhase;
      return { clip: "run", key: "run", time: () => phase };
    }
    return { clip: "idle", key: "idle", time: (t) => wrap(t, c.idle.duration) };
  }

  /** The clip layers for this frame: base clips (weights sum to 1) and the additive flinch. */
  update(now: number, s: FigureState): Layer[] {
    const dt = this.lastNow === null ? 0 : Math.max(0, Math.min(0.25, now - this.lastNow));
    this.lastNow = now;
    const want = this.choose(now, s, dt);
    this.chosen = want.clip;
    if (want.key !== this.currentKey) {
      const fadeIn = FADE_IN[want.clip];
      // Everything that plays fades out over the new clip's fade-in; a clip that restarts (an attack after an
      // attack) gets a new track.
      if (fadeIn > 0) for (const t of this.tracks) t.fade = -1 / fadeIn;
      else this.tracks.length = 0;
      this.tracks.push({
        clip: want.clip,
        playClip: want.playClip ?? want.clip,
        weight: fadeIn > 0 ? 0 : 1,
        fade: fadeIn > 0 ? 1 / fadeIn : 0,
        time: want.time,
      });
      this.current = want.clip;
      this.currentKey = want.key;
    } else {
      // Same clip, same start: its time function may carry new state (the run phase).
      const top = this.tracks[this.tracks.length - 1];
      if (top) top.time = want.time;
    }
    for (const t of this.tracks) t.weight = Math.max(0, Math.min(1, t.weight + t.fade * dt));
    const top = this.tracks[this.tracks.length - 1];
    this.tracks = this.tracks.filter((t) => t.weight > 0 || t === top);
    if (this.tracks.length > 4) this.tracks.splice(0, this.tracks.length - 4);
    // Normalise, so that the base layers always add up to one pose.
    let sum = 0;
    for (const t of this.tracks) sum += t.weight;
    if (sum > 1e-6) for (const t of this.tracks) t.weight /= sum;
    else top.weight = 1;
    const out: Layer[] = [];
    for (const t of this.tracks) {
      const spec = this.clips[t.clip];
      const dur = this.clipDurationOf(t.clip, t.playClip);
      const raw = t.time(now);
      const time = spec.loop ? wrap(raw, dur) : Math.max(0, Math.min(dur - 1e-4, raw));
      out.push({ clip: t.playClip, time, weight: t.weight });
    }
    // The flinch: an additive layer on the upper body, not while lying, stunned, dashing or channelling.
    const since = now - this.hitAt;
    const hitDur = this.clips.hit.duration;
    const base = this.current;
    if (base === "death" && this.deathAt !== null) {
      const weight = fallFrame(now - this.deathAt).contact;
      if (weight > 0) out.push({ clip: "hit", time: markerOf(this.clips.hit, "peak", hitDur / 2), weight, additive: true });
    } else if (since >= 0 && since < hitDur && base !== "stun" && base !== "dash" && base !== "respawn") {
      const peak = markerOf(this.clips.hit, "peak", hitDur / 2);
      const time = this.heavyHit ? peak + Math.max(0, since - this.hitHold) : since;
      const gain = this.heavyHit ? 1 : HIT_WEIGHT * Math.min(1, since / 0.04);
      const weight = gain * (1 - smooth(time, hitDur * 0.6, hitDur));
      if (weight > 0) out.push({ clip: "hit", time, weight, additive: true });
    }
    return out;
  }
}

function smooth(x: number, a: number, b: number): number {
  if (b <= a) return x >= b ? 1 : 0;
  const t = Math.max(0, Math.min(1, (x - a) / (b - a)));
  return t * t * (3 - 2 * t);
}
