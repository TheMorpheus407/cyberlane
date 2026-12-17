// Prediction of the own casts, the pattern of the predicted basic attack (attackPredict.ts) applied to Programs.
//
// Between the release of a Program key and the server's cast drawn at render time lie the wait for the command
// window, the view after it and the render delay (170 to 260 ms in the 4v4 modes, measured). The own Operative
// already lives in the present (predict.ts), so its casts are predicted there too: at the release the wind-up
// starts at the drawn Operative, and what the core will create when the wind-up ends (travelling shots, homing
// shots, zones, telegraphs, traps, the flash of an instant area) is drawn from then on, with the core's timing
// and geometry (the Program's own tree, walls from the core's grid). The core applies the cast at the next window
// boundary; the prediction runs ahead of it by that wait, exactly like the predicted movement.
//
// Only the own presentation is predicted: no hits, no damage numbers, no statuses on anyone. A predicted shot that
// stops at the first unit waits where it would meet a unit (it fades there without an impact); if the server's
// shot is later seen beyond that unit, the predicted shot flies on. Damage keeps coming from the server.
//
// Each prediction waits for the server's cast event (two command windows and 9 ticks, as the basic attack). It
// is taken back (faded out, in the refused style) when the server or the core refuses the command, when the core
// drops it for a later action in the same window, when the cast event does not come in time, or when the wind-up
// is interrupted before anything was created. Once the server's own shot or zone is in a view, the prediction is
// moved onto it (position, direction, timing) and the server's copy is not drawn a second time.
//
// Pure: no DOM, no three.js. The game feeds it the clock (estimated server tick of the present), the views, and
// the drawn positions; it hands back hologram shapes.
import type { EntityView, PlayerView, ViewEvent, ZoneView } from "@cyberlane/protocol";
import type { CNode, CompiledProgram } from "@cyberlane/sim";
import type { CastShape, DamageLook, ProgramInfo } from "../programs/model.ts";
import type { HoloShape, HoloStyle } from "./holograms.ts";

/** Ticks a prediction waits for the server's cast event, on top of two command windows (as the basic attack). */
export const CONFIRM_SLACK_TICKS = 9;
/** How long a taken-back prediction takes to fade out. */
const TAKE_BACK_MS = 220;
/** How long the flash of an instant area stays. */
const AREA_MS = 260;
/** How long a shot that reached its end, or waits at a unit, takes to fade. */
const END_FADE_MS = 90;
/** Half-life of the visual offset when a prediction is moved onto the server's object. */
const SMOOTH_HALF_LIFE_MS = 60;
/** A shot is seen past a unit it waited at by this much before it flies on. */
const PASSED_MARGIN = 0.6;

export interface DrawnUnit {
  id: number;
  x: number;
  y: number;
  radius: number;
  team: string;
  /** operative, drone, neutral or structure. */
  kind: string;
}

export interface CastAimInfo {
  /** Caster position at the release (the predicted Operative). */
  sx: number;
  sy: number;
  /** Aim point the command carries (the cursor); for targeted casts the cursor as well. */
  ax: number;
  ay: number;
  /** Unit the cast names, with its drawn position at the release. */
  target: { id: number; x: number; y: number; radius: number } | null;
  /** The own team: shots stop at units of the sides they affect. */
  team: string;
}

interface ShotPiece {
  kind: "shot";
  /** Estimated server tick (prediction's present) at which the shot leaves; it travels from then on. */
  start: number;
  ox: number;
  oy: number;
  dx: number;
  dy: number;
  /** Metres per tick. */
  speed: number;
  range: number;
  width: number;
  /** Stops at the first unit it affects (hit.first); piercing and returning shots fly through. */
  stopsAtUnit: boolean;
  returns: boolean;
  side: string;
  affects: string[];
  /** Distance at which a wall ends it (the core's step-wise wall test), else the range. */
  wall: number;
  /** Distance at which it waits at a unit it may hit, and that unit. */
  held: number | null;
  heldUnit: number;
  heldMs: number;
  /** Units the server's shot was seen to pass. */
  passed: number[];
  /** Furthest distance drawn so far (the unit test sweeps from here). */
  drawn: number;
  /** The shot ended (range, wall, the server's shot gone): it fades from here. */
  endedMs: number | null;
  serverId: number | null;
  lastServerTick: number;
  lastServerDist: number;
  offX: number;
  offY: number;
  /** Exact render-tick impact scheduled from the server's damage event (keeps bolt synchronized with hit flash). */
  hitTick: number | null;
  hitTarget: number;
  /** Live rendered distance along the shot ray when render-tick pacing is active. */
  visualD: number | null;
  lastDrawMs: number;
}

interface HomingPiece {
  kind: "homing";
  start: number;
  /** Metres per tick. */
  speed: number;
  target: number;
  x: number;
  y: number;
  started: boolean;
  lastTick: number;
  endedMs: number | null;
  serverId: number | null;
}

interface ZonePiece {
  kind: "zone";
  mode: "zone" | "telegraph" | "trap";
  start: number;
  /** Tick (present) at which it ends; a telegraph lands then. */
  end: number;
  x: number;
  y: number;
  radius: number;
  follow: boolean;
  serverId: number | null;
  offX: number;
  offY: number;
}

interface AreaPiece {
  kind: "area";
  start: number;
  shape: HoloShape;
  startedMs: number | null;
}

type Piece = ShotPiece | HomingPiece | ZonePiece | AreaPiece;

export interface PredictedCast {
  /** Command number of the cast (negative while it waits to be sent). */
  n: number;
  program: string;
  info: ProgramInfo;
  /** Recast stage the cast runs (0 = the first cast). */
  stage: number;
  look: DamageLook;
  /** Prediction's present at the release. */
  t0: number;
  /** Ticks of wind-up. */
  windup: number;
  /** Channel length in ticks (0 for other Programs). */
  channel: number;
  aim: CastAimInfo;
  pieces: Piece[];
  state: "pending" | "confirmed" | "takenBack";
  takenBackMs: number | null;
  /** Tick at which the server applies the command (from the acknowledgement), and its window. */
  applies: number | null;
  window: number | null;
  /** The owner ended a channel early (moved, attacked, stopped). */
  cutAt: number | null;
  /** For the measurements: a frame drew its wind-up / one of its objects. */
  drawnEffect: boolean;
  drawnObject: boolean;
  /** Optional render-tick synchronization (enabled only for OMA's non-projectile casts so wind-up & burst align to server hit). */
  renderSynced?: boolean;
  renderUseEst?: boolean;
  renderStartTick?: number;
  renderHitTick?: number;
  renderReleased?: boolean;
}

export interface DrawReport {
  /** Casts whose first visible effect / first object this frame drew. */
  effect: number[];
  object: number[];
}

export interface CastPredictorOptions {
  tickRate: number;
  windowTicks: number;
  /** Line test of the core's grid (open cells): travelling shots end at walls. */
  lineClear(ax: number, ay: number, bx: number, by: number): boolean;
  /** Map size: aim points are clamped to it like the core does. */
  width: number;
  height: number;
}

function ticksOf(tickRate: number, seconds: number): number {
  if (seconds <= 0) return 0;
  return Math.max(1, Math.round(seconds * tickRate));
}

function kidsOf(prog: CompiledProgram, n: CNode, slot: string): CNode[] {
  return (n.kids[slot] ?? []).map((k) => prog.nodes[k]);
}

/** The list a cast of `stage` runs at its release: the activation's `do` (or a channel's `onStart`), or a stage's `do`. */
export function castLevel(prog: CompiledProgram, stage: number): { slot: string; node: CNode }[] {
  const root = prog.nodes[0];
  if (stage > 0 && prog.recast !== null) {
    const stages = prog.recast.kids.stages ?? [];
    const s = stages[stage - 1];
    if (s !== undefined) return [{ slot: "do", node: prog.nodes[s] }];
  }
  if (prog.kind === "channel") return [{ slot: "onStart", node: root }];
  return [{ slot: "do", node: root }];
}

/** Distance along a shot's path at which the core's step-wise wall test ends it (or the range). */
export function wallDistance(lineClear: CastPredictorOptions["lineClear"], ox: number, oy: number, dx: number, dy: number, step: number, range: number): number {
  let d = 0;
  const s = Math.max(0.05, step);
  while (d < range) {
    const next = Math.min(range, d + s);
    if (!lineClear(ox + dx * d, oy + dy * d, ox + dx * next, oy + dy * next)) return d;
    d = next;
  }
  return range;
}

/**
 * The shapes of a wind-up at the caster: the aimed line, cone or circle, a target mark on a named unit, or a ring.
 * Shared with the drawing of other Operatives' wind-ups (programFx.ts).
 */
export function windupShapes(
  shape: CastShape | null,
  caster: { x: number; y: number; r: number },
  aim: { x: number; y: number },
  target: { x: number; y: number; r: number } | null,
  named: boolean,
): HoloShape[] {
  const dx0 = aim.x - caster.x;
  const dy0 = aim.y - caster.y;
  const d0 = Math.sqrt(dx0 * dx0 + dy0 * dy0);
  const dx = d0 > 1e-3 ? dx0 / d0 : 1;
  const dy = d0 > 1e-3 ? dy0 / d0 : 0;
  if (named) return target ? [{ kind: "target", x: target.x, y: target.y, radius: target.r }] : [];
  if (!shape) return [{ kind: "ring", x: caster.x, y: caster.y, inner: caster.r + 0.2, outer: caster.r + 0.5 }];
  switch (shape.kind) {
    case "line":
      return [{ kind: "line", x: caster.x, y: caster.y, dx, dy, length: shape.length, width: shape.width }];
    case "cone":
      return [{ kind: "cone", x: caster.x, y: caster.y, dx, dy, range: shape.range, angle: shape.angle }];
    case "circle": {
      const d = Math.min(d0, shape.range);
      return [{ kind: "circle", x: caster.x + dx * d, y: caster.y + dy * d, radius: shape.radius }];
    }
    case "nova":
      return [{ kind: "circle", x: caster.x, y: caster.y, radius: shape.radius }];
    case "move":
      return [{ kind: "line", x: caster.x, y: caster.y, dx, dy, length: Math.min(shape.distance, Math.max(d0, 1)), width: caster.r * 2 }];
    default:
      return [{ kind: "ring", x: caster.x, y: caster.y, inner: caster.r + 0.2, outer: caster.r + 0.5 }];
  }
}

/**
 * What the core creates when a cast of `info` (stage `stage`) is released at `aim`: the pieces with their delay in
 * ticks after the release. Mirrors the resolvers of the deliveries and world objects at cast level
 * (packages/sim/src/programs/blocks/del.ts, wld.ts; objects.ts); effects, movement and anything below a hit or a
 * condition are left to the server.
 */
export function planCast(info: ProgramInfo, stage: number, aim: CastAimInfo, opts: CastPredictorOptions): { delay: number; piece: Piece }[] {
  const prog = info.prog;
  const rate = opts.tickRate;
  const out: { delay: number; piece: Piece }[] = [];
  // The cast's direction and aim point, as castProgram sets them: the aim point clamped to the map, the direction
  // from the caster towards it (the enemy side of the map without one).
  const ax = Math.max(0, Math.min(opts.width, aim.ax));
  const ay = Math.max(0, Math.min(opts.height, aim.ay));
  let dx = aim.team === "A" ? 1 : -1;
  let dy = 0;
  const vx = ax - aim.sx;
  const vy = ay - aim.sy;
  const vd = Math.sqrt(vx * vx + vy * vy);
  if (vd > 1e-6) {
    dx = vx / vd;
    dy = vy / vd;
  }
  const at = (x: number, y: number): { x: number; y: number } => ({ x, y });
  const pulledIn = (range: number): { x: number; y: number } => {
    if (vd <= range || vd < 1e-6) return at(ax, ay);
    return at(aim.sx + dx * range, aim.sy + dy * range);
  };
  const visit = (n: CNode, delay: number, place: { x: number; y: number }, atCast: boolean): void => {
    const p = n.p;
    switch (n.block) {
      case "del.line": {
        const hit = (n.kids.hit ?? []).length > 0 ? prog.nodes[n.kids.hit[0]] : null;
        const rule = hit === null ? "hit.first" : hit.block;
        const speed = (p.speed as number) / rate;
        const range = p.range as number;
        out.push({
          delay,
          piece: {
            kind: "shot",
            start: 0,
            ox: place.x,
            oy: place.y,
            dx,
            dy,
            speed,
            range,
            width: p.width as number,
            stopsAtUnit: rule === "hit.first",
            returns: rule === "hit.return",
            side: p.side as string,
            affects: (p.affects as string[]).slice(),
            wall: wallDistance(opts.lineClear, place.x, place.y, dx, dy, speed, range),
            held: null,
            heldUnit: -1,
            heldMs: 0,
            passed: [],
            drawn: 0,
            endedMs: null,
            serverId: null,
            lastServerTick: -1,
            lastServerDist: 0,
            offX: 0,
            offY: 0,
            hitTick: null,
            hitTarget: -1,
            visualD: null,
            lastDrawMs: 0,
          },
        });
        return;
      }
      case "del.line_area":
        out.push({ delay, piece: { kind: "area", start: 0, startedMs: null, shape: { kind: "line", x: place.x, y: place.y, dx, dy, length: p.range as number, width: p.width as number } } });
        return;
      case "del.cone":
        out.push({ delay, piece: { kind: "area", start: 0, startedMs: null, shape: { kind: "cone", x: place.x, y: place.y, dx, dy, range: p.range as number, angle: p.angle as number } } });
        return;
      case "del.nova":
        out.push({ delay, piece: { kind: "area", start: 0, startedMs: null, shape: { kind: "circle", x: place.x, y: place.y, radius: p.radius as number } } });
        return;
      case "del.circle": {
        const c = atCast ? pulledIn(p.range as number) : place;
        const wait = ticksOf(rate, p.delay as number);
        if (wait > 0) {
          out.push({ delay, piece: { kind: "zone", mode: "telegraph", start: 0, end: wait, x: c.x, y: c.y, radius: p.radius as number, follow: false, serverId: null, offX: 0, offY: 0 } });
        } else {
          out.push({ delay, piece: { kind: "area", start: 0, startedMs: null, shape: { kind: "circle", x: c.x, y: c.y, radius: p.radius as number } } });
        }
        for (const k of kidsOf(prog, n, "atPoint")) visit(k, delay + wait, c, false);
        return;
      }
      case "wld.zone":
        out.push({
          delay,
          piece: { kind: "zone", mode: "zone", start: 0, end: ticksOf(rate, p.seconds as number), x: place.x, y: place.y, radius: p.radius as number, follow: p.follow === true, serverId: null, offX: 0, offY: 0 },
        });
        return;
      case "wld.trap": {
        const c = atCast ? pulledIn(p.range as number) : place;
        out.push({ delay, piece: { kind: "zone", mode: "trap", start: 0, end: ticksOf(rate, p.seconds as number), x: c.x, y: c.y, radius: p.radius as number, follow: false, serverId: null, offX: 0, offY: 0 } });
        return;
      }
      case "del.delay": {
        const repeat = p.repeat as number;
        for (let i = 0; i < repeat; i++) {
          const wait = ticksOf(rate, (p.seconds as number) + i * (p.interval as number));
          for (const k of kidsOf(prog, n, "then")) visit(k, delay + wait, place, atCast);
        }
        return;
      }
      case "del.target_enemy":
        if ((p.speed as number) > 0 && aim.target !== null) {
          out.push({ delay, piece: { kind: "homing", start: 0, speed: (p.speed as number) / rate, target: aim.target.id, x: place.x, y: place.y, started: false, lastTick: 0, endedMs: null, serverId: null } });
        }
        return;
      default:
        // Effects, movement, conditions (their branch depends on state the client cannot know for sure), and
        // anything else: the server shows them.
        return;
    }
  };
  for (const level of castLevel(prog, stage)) {
    for (const k of kidsOf(prog, level.node, level.slot)) visit(k, 0, at(aim.sx, aim.sy), true);
  }
  // A channel's ticks and completion, at their times (taken back if the channel ends early).
  if (stage === 0 && prog.kind === "channel") {
    const root = prog.nodes[0];
    const secs = ticksOf(rate, root.p.seconds as number);
    const interval = ticksOf(rate, root.p.interval as number);
    for (let t = interval; t > 0 && t < secs; t += interval) for (const k of kidsOf(prog, root, "onTick")) visit(k, t, at(aim.sx, aim.sy), true);
    for (const k of kidsOf(prog, root, "onComplete")) visit(k, secs, at(aim.sx, aim.sy), true);
  }
  return out;
}

function accepts(side: string, affects: string[], myTeam: string, u: DrawnUnit): boolean {
  const enemy = u.team !== myTeam;
  if (side === "enemy" && !enemy) return false;
  if (side === "ally" && enemy) return false;
  return affects.indexOf(u.kind) >= 0;
}

/** A wind-up shape fades in over the first third of the wind-up; its outline is at half strength from the start, so the area reads at once. */
export function windupEaseIn(progress: number): number {
  const u = Math.max(0, Math.min(1, progress / 0.33));
  return 0.5 + 0.5 * u * u * (3 - 2 * u);
}

export class CastPredictor {
  readonly casts: PredictedCast[] = [];
  readonly stats = { predicted: 0, confirmed: 0, takenBack: 0, corrected: 0, resumed: 0 };
  private readonly opts: CastPredictorOptions;
  /** Server handles of own shots and zones that a prediction stands for (not drawn again), with the last tick seen. */
  private readonly covered = new Map<number, number>();
  /** Handles of own shots and zones that existed before a prediction could claim them. */
  private readonly known = new Set<number>();
  private lastFrameMs = 0;

  constructor(opts: CastPredictorOptions) {
    this.opts = opts;
  }

  contact(program: string, target: number): void {
    for (const cast of this.casts) if (cast.program === program) {
      for (const part of cast.pieces) if (part.kind === "shot" && part.stopsAtUnit && part.heldUnit === target) {
        part.endedMs = -Infinity;
      }
    }
  }

  private get confirmTicks(): number {
    return 2 * this.opts.windowTicks + CONFIRM_SLACK_TICKS;
  }

  /** The release: the cast starts in the present. Returns the prediction. */
  begin(
    n: number,
    info: ProgramInfo,
    stage: number,
    aim: CastAimInfo,
    est: number,
    renderSync?: { startTick: number; hitTick: number; useEst?: boolean },
  ): PredictedCast {
    const windup = ticksOf(this.opts.tickRate, info.castSeconds);
    const channel = info.kind === "channel" && stage === 0 ? ticksOf(this.opts.tickRate, info.prog.nodes[0].p.seconds as number) : 0;
    const pieces = planCast(info, stage, aim, this.opts).map(({ delay, piece }) => {
      // Ticks as views count them (the tick after a step): what a cast without wind-up creates when its command
      // is applied moves in that same step; what the Program phase creates (after a wind-up or a delay) is there
      // from the next tick on (runtime.ts, objects.ts, systems/step.ts).
      piece.start = est + windup + delay + (windup > 0 || delay > 0 ? 1 : 0);
      if (piece.kind === "zone") piece.end += piece.start;
      return piece;
    });
    const c: PredictedCast = {
      n,
      program: info.id,
      info,
      stage,
      look: info.look,
      t0: est,
      windup,
      channel,
      aim,
      pieces,
      state: "pending",
      takenBackMs: null,
      applies: null,
      window: null,
      cutAt: null,
      drawnEffect: false,
      drawnObject: false,
      renderSynced: renderSync ? true : undefined,
      renderUseEst: renderSync?.useEst ? true : undefined,
      renderStartTick: renderSync?.startTick,
      renderHitTick: renderSync?.hitTick,
      renderReleased: false,
    };
    this.casts.push(c);
    if (this.casts.length > 24) this.casts.shift();
    this.stats.predicted++;
    return c;
  }

  /** Updates the authoritative render hit tick for a render-synced predicted cast. */
  setRenderHitTick(n: number, hitTick: number): void {
    for (const c of this.casts) {
      if (c.n === n && c.renderSynced) {
        c.renderHitTick = hitTick;
        return;
      }
    }
  }

  /** Releases a render-synced cast's instant area burst on the exact server hit frame. */
  releaseRenderSynced(n: number, nowMs: number): void {
    for (const c of this.casts) {
      if (c.n === n && c.renderSynced) {
        c.renderReleased = true;
        for (const p of c.pieces) {
          if (p.kind === "area" && p.startedMs === null) p.startedMs = nowMs;
        }
        return;
      }
    }
  }

  /** Tick (present) until which the own Operative stands: the wind-up or channel of a cast that is not taken back. */
  busyUntil(): number {
    let t = -Infinity;
    for (const c of this.casts) {
      if (c.state === "takenBack") continue;
      const end = c.cutAt ?? c.t0 + c.windup + c.channel;
      if (end > t) t = end;
    }
    return t;
  }

  /**
   * Estimated tick before which a further cast would reach the core while an own wind-up or channel still runs
   * there (the core refuses it as busy: commands apply before the wind-up ends in the same tick). The server's
   * wind-up starts at the acknowledged tick; until the acknowledgement it is taken to start one window after the
   * release. On the client's clock, which lags the server's by the one-way delay, a cast sent from this tick on
   * arrives after the wind-up.
   */
  serverBusyUntil(): number {
    let t = -Infinity;
    for (const c of this.casts) {
      if (c.state === "takenBack" || c.windup + c.channel === 0) continue;
      const start = c.applies ?? c.t0 + this.opts.windowTicks;
      const end = c.cutAt !== null ? c.cutAt + this.lead(c) : start + c.windup + c.channel;
      if (end > t) t = end;
    }
    return t;
  }

  /** A command number assigned later (the cast waited for an earlier window to close). */
  renumber(from: number, to: number): void {
    for (const c of this.casts) if (c.n === from) c.n = to;
  }

  ack(n: number, applies: number, window: number): void {
    for (const c of this.casts) {
      if (c.n !== n) continue;
      c.applies = applies;
      c.window = window;
    }
  }

  /** The lead of the prediction over the server for this cast, in ticks (0 until acknowledged). */
  private lead(c: PredictedCast): number {
    return c.applies !== null ? Math.max(0, c.applies - c.t0) : 0;
  }

  /**
   * The server's cast event for an own cast arrived (in a view). Returns true if a prediction stands for it: the
   * caller then does not draw the server's wind-up a second time.
   */
  confirm(ev: Extract<ViewEvent, { type: "cast" }>): boolean {
    for (const c of this.casts) {
      if (c.state !== "pending" || c.program !== ev.program) continue;
      c.state = "confirmed";
      // The tick of the event is the tick the core applied the command.
      c.applies ??= ev.tick;
      this.stats.confirmed++;
      return true;
    }
    return false;
  }

  /** The command was refused (by the server or the core), or dropped for a later action in its window. */
  takeBack(n: number, nowMs: number): boolean {
    for (const c of this.casts) {
      if (c.n !== n || c.state === "takenBack") continue;
      c.state = "takenBack";
      c.takenBackMs = nowMs;
      this.stats.takenBack++;
      return true;
    }
    return false;
  }

  /** Everything not confirmed yet is taken back (the own Operative went offline). */
  takeBackAll(nowMs: number): void {
    for (const c of this.casts) {
      if (c.state === "takenBack") continue;
      c.state = "takenBack";
      c.takenBackMs = nowMs;
      this.stats.takenBack++;
    }
  }

  /**
   * The core ended a wind-up or channel of `program` without its effect (interrupted, target gone, died, rebuilt):
   * what the prediction had not created yet is taken back; what was already out stays as it is.
   */
  castEnded(program: string, est: number, nowMs: number): void {
    for (let i = this.casts.length - 1; i >= 0; i--) {
      const c = this.casts[i];
      if (c.program !== program || c.state === "takenBack") continue;
      const future = c.pieces.filter((p) => p.start > est - this.lead(c));
      if (future.length === c.pieces.length) {
        c.state = "takenBack";
        c.takenBackMs = nowMs;
        this.stats.takenBack++;
      } else {
        c.pieces = c.pieces.filter((p) => future.indexOf(p) < 0);
        c.cutAt = est;
      }
      return;
    }
  }

  /** The owner moved, attacked or stopped: a channel ends there (the core does the same, runtime.ts). */
  ownerActed(est: number): void {
    for (const c of this.casts) {
      if (c.state === "takenBack" || c.channel === 0) continue;
      const end = c.t0 + c.windup + c.channel;
      if (est >= c.t0 + c.windup && est < end) {
        c.cutAt = est;
        c.pieces = c.pieces.filter((p) => p.start <= est);
      }
    }
  }

  /** Schedules exact render-tick contact for a predicted skillshot when the server's damage event arrives. */
  scheduleHit(program: string, target: number, tick: number): void {
    for (let i = this.casts.length - 1; i >= 0; i--) {
      const c = this.casts[i];
      if (c.program !== program || c.state === "takenBack") continue;
      for (const p of c.pieces) {
        if (p.kind !== "shot" || !p.stopsAtUnit || p.hitTick !== null) continue;
        p.hitTick = tick;
        p.hitTarget = target;
        // Keep the bolt visible until renderTick reaches hitTick even if onView already observed the server shot end.
        p.endedMs = null;
        p.held = null;
        p.heldUnit = -1;
        return;
      }
    }
  }

  /** True if the server's shot or zone with this handle is shown by a prediction (do not draw it again). */
  covers(handle: number): boolean {
    return this.covered.has(handle);
  }

  /**
   * A view arrived: matches the server's new own shots and zones to the predictions, moves the predictions onto
   * them, lets shots that waited at a unit fly on when the server's shot passed it, ends shots the server's shot
   * no longer exists for, and takes back predictions the server did not confirm in time.
   */
  onView(view: PlayerView, est: number, nowMs: number): void {
    const selfId = view.self.id;
    const T = view.tick;
    if (!view.self.alive) this.takeBackAll(nowMs);
    for (const c of this.casts) {
      if (c.state === "pending" && est - c.t0 > this.confirmTicks) {
        c.state = "takenBack";
        c.takenBackMs = nowMs;
        this.stats.takenBack++;
      }
    }
    const shots = new Map<number, EntityView>();
    for (const e of view.entities) {
      if (e.kind === "projectile" && (e.subtype === "program" || e.subtype === "homing") && e.sourceId === selfId) shots.set(e.id, e);
    }
    const zones = new Map<number, ZoneView>();
    for (const z of view.zones) if (z.sourceId === selfId) zones.set(z.id, z);

    // Pieces whose server object vanished.
    for (const c of this.casts) {
      for (const p of c.pieces) {
        if (p.kind === "zone" || p.kind === "area" || p.serverId === null) continue;
        if (shots.has(p.serverId) || p.endedMs !== null) continue;
        if (p.kind === "shot") {
          // If render-tick impact is already scheduled, drawShot ends the bolt on the exact hit frame.
          if (p.hitTick !== null) continue;
          // Gone before its range end: it hit something or a wall. The prediction ends where it is now (it usually
          // already waits at the unit it met).
          p.endedMs = nowMs;
        } else {
          p.endedMs = nowMs;
        }
      }
      for (const p of c.pieces) {
        if (p.kind !== "zone" || p.serverId === null || zones.has(p.serverId)) continue;
        const goneAt = T - this.lead(c);
        if (goneAt < p.end) p.end = Math.max(est - 1, goneAt);
      }
    }

    // New server objects: claim them for predictions of the same Program.
    for (const [id, e] of shots) {
      if (this.covered.has(id)) {
        this.covered.set(id, T);
        this.follow(e, T);
        continue;
      }
      if (this.known.has(id)) continue;
      this.known.add(id);
      const claimed = this.claimShot(e, T, est, nowMs);
      if (claimed) this.covered.set(id, T);
    }
    for (const [id, z] of zones) {
      if (this.covered.has(id)) {
        this.covered.set(id, T);
        continue;
      }
      if (this.known.has(id)) continue;
      this.known.add(id);
      if (this.claimZone(z, T)) this.covered.set(id, T);
    }
    for (const [id, last] of this.covered) if (last < T - 90) this.covered.delete(id);
    if (this.known.size > 600) {
      const keep = [...this.known].slice(-300);
      this.known.clear();
      for (const k of keep) this.known.add(k);
    }
    // Forget predictions that are over.
    for (let i = this.casts.length - 1; i >= 0; i--) {
      const c = this.casts[i];
      const over = c.state === "takenBack" ? c.takenBackMs !== null && nowMs - c.takenBackMs > TAKE_BACK_MS * 2 : this.finished(c, est, nowMs);
      if (over) this.casts.splice(i, 1);
    }
  }

  private finished(c: PredictedCast, est: number, nowMs: number): boolean {
    if (c.renderSynced && !c.renderReleased) {
      return est - c.t0 > this.confirmTicks + 20;
    }
    if (est < c.t0 + c.windup + c.channel + 2) return false;
    for (const p of c.pieces) {
      if (p.kind === "zone" && est < p.end + 2) return false;
      if (p.kind === "area" && (p.startedMs === null || nowMs - p.startedMs < AREA_MS)) return false;
      if ((p.kind === "shot" || p.kind === "homing") && (p.endedMs === null || nowMs - p.endedMs < END_FADE_MS * 2)) return false;
    }
    return c.state === "confirmed" || est - c.t0 > this.confirmTicks;
  }

  private claimShot(e: EntityView, T: number, est: number, nowMs: number): boolean {
    if (e.program === null) return false;
    const speed = Math.sqrt(e.vx * e.vx + e.vy * e.vy);
    for (const c of this.casts) {
      if (c.program !== e.program || c.state === "takenBack") continue;
      for (const p of c.pieces) {
        if (p.kind === "area" || p.serverId !== null) continue;
        if (e.subtype === "homing" && p.kind === "homing") {
          p.serverId = e.id;
          return true;
        }
        if (e.subtype !== "program" || p.kind !== "shot") continue;
        const ux = speed > 1e-6 ? e.vx / speed : p.dx;
        const uy = speed > 1e-6 ? e.vy / speed : p.dy;
        if (ux * p.dx + uy * p.dy < 0.8) continue;
        p.serverId = e.id;
        this.moveOnto(c, p, e, T, nowMs);
        void est;
        return true;
      }
    }
    return false;
  }

  /** Puts a predicted shot on the server's path and timing, keeping the drawn position (the offset fades out). */
  private moveOnto(c: PredictedCast, p: ShotPiece, e: EntityView, T: number, nowMs: number): void {
    const speedTick = Math.sqrt(e.vx * e.vx + e.vy * e.vy) / this.opts.tickRate;
    if (speedTick <= 1e-6 || p.returns) return;
    const travelled = Math.max(0, p.range - e.rangeLeft);
    const ux = (e.vx / this.opts.tickRate) / speedTick;
    const uy = (e.vy / this.opts.tickRate) / speedTick;
    const before = this.shotPos(p, p.drawn);
    // The server's shot at view tick T stands for the prediction's present T - lead.
    p.ox = e.x - ux * travelled;
    p.oy = e.y - uy * travelled;
    p.dx = ux;
    p.dy = uy;
    p.speed = speedTick;
    p.start = T - this.lead(c) - travelled / speedTick;
    p.wall = wallDistance(this.opts.lineClear, p.ox, p.oy, p.dx, p.dy, p.speed, p.range);
    const after = this.shotPos(p, p.drawn);
    p.offX += before.x - after.x;
    p.offY += before.y - after.y;
    p.lastServerTick = T;
    p.lastServerDist = travelled;
    this.stats.corrected++;
    void nowMs;
  }

  /** A server shot already claimed: a shot that waits at a unit flies on once the server's shot is past it. */
  private follow(e: EntityView, T: number): void {
    for (const c of this.casts) {
      for (const p of c.pieces) {
        if (p.kind !== "shot" || p.serverId !== e.id) continue;
        const travelled = Math.max(0, p.range - e.rangeLeft);
        p.lastServerTick = T;
        p.lastServerDist = travelled;
        if (p.held !== null && travelled > p.held + PASSED_MARGIN) {
          p.passed.push(p.heldUnit);
          p.held = null;
          p.heldUnit = -1;
          this.stats.resumed++;
        }
        return;
      }
    }
  }

  private claimZone(z: ZoneView, T: number): boolean {
    if (z.program === null) return false;
    for (const c of this.casts) {
      if (c.program !== z.program || c.state === "takenBack") continue;
      for (const p of c.pieces) {
        if (p.kind !== "zone" || p.serverId !== null || p.mode !== z.kind) continue;
        if (!p.follow && Math.hypot(p.x - z.x, p.y - z.y) > p.radius + 2.5) continue;
        p.serverId = z.id;
        if (!p.follow) {
          p.offX += p.x - z.x;
          p.offY += p.y - z.y;
          p.x = z.x;
          p.y = z.y;
        }
        // The server's zone at view tick T stands for the prediction's present T - lead.
        if (z.ticksLeft !== null) p.end = T - this.lead(c) + z.ticksLeft;
        else p.end = Infinity;
        this.stats.corrected++;
        return true;
      }
    }
    return false;
  }

  private shotPos(p: ShotPiece, d: number): { x: number; y: number } {
    return { x: p.ox + p.dx * d, y: p.oy + p.dy * d };
  }

  /**
   * One frame: hands every predicted shape to `out`. `self` is the drawn own Operative, `units` the drawn units
   * (other than the own Operative) a shot may meet, `unitAt` the drawn position of a unit by handle.
   */
  draw(
    est: number,
    nowMs: number,
    self: { x: number; y: number; r: number } | null,
    units: DrawnUnit[],
    unitAt: (id: number) => { x: number; y: number; r: number } | null,
    color: number,
    out: (shape: HoloShape, style: HoloStyle, shot?: object) => void,
    renderTick?: number,
  ): DrawReport {
    const report: DrawReport = { effect: [], object: [] };
    const dtMs = this.lastFrameMs > 0 ? Math.min(100, nowMs - this.lastFrameMs) : 16;
    this.lastFrameMs = nowMs;
    const decay = Math.pow(0.5, dtMs / SMOOTH_HALF_LIFE_MS);
    for (const c of this.casts) {
      const fade = c.state === "takenBack" && c.takenBackMs !== null ? Math.max(0, 1 - (nowMs - c.takenBackMs) / TAKE_BACK_MS) : 1;
      if (fade <= 0) continue;
      const refused = c.state === "takenBack";
      let effect = false;
      let object = false;
      // Wind-up, then the channel ring, at the drawn Operative. The wind-up stays up to the tick its objects appear.
      const windEnd = c.t0 + c.windup;
      if (c.renderSynced && c.renderStartTick !== undefined && c.renderHitTick !== undefined && (c.renderUseEst || renderTick !== undefined)) {
        const clk = c.renderUseEst ? est : (renderTick as number);
        if (self && c.windup > 0 && !c.renderReleased && clk < c.renderHitTick && (c.cutAt === null || est < c.cutAt)) {
          const target = c.aim.target ? unitAt(c.aim.target.id) : null;
          const st = c.info.stages[Math.min(c.stage, c.info.stages.length - 1)];
          const named = c.aim.target !== null && (st.aim === "enemy" || st.aim === "ally");
          const span = Math.max(1, c.renderHitTick - c.renderStartTick);
          const progress = Math.max(0, Math.min(1, (clk - c.renderStartTick) / span));
          const fallback = c.aim.target ? { x: c.aim.target.x, y: c.aim.target.y, r: c.aim.target.radius } : null;
          const windOpacity = named ? 0.68 : 0.22;
          for (const s of windupShapes(st.shape, self, { x: c.aim.ax, y: c.aim.ay }, target ?? fallback, named)) {
            out(s, { color, look: c.look, opacity: windOpacity * fade * windupEaseIn(progress), progress, invalid: refused });
          }
          effect = true;
        }
        for (const p of c.pieces) {
          if (p.kind === "area") {
            if (!c.renderReleased && clk < c.renderHitTick) continue;
          } else if (est < p.start) {
            continue;
          }
          const drew = this.drawPiece(c, p, est, nowMs, decay, self, units, unitAt, color, fade, refused, out, renderTick);
          if (drew) {
            effect = true;
            object = true;
          }
        }
      } else {
        if (self && c.windup > 0 && est >= c.t0 && est < windEnd + 1 && (c.cutAt === null || est < c.cutAt)) {
          const target = c.aim.target ? unitAt(c.aim.target.id) : null;
          const st = c.info.stages[Math.min(c.stage, c.info.stages.length - 1)];
          const named = c.aim.target !== null && (st.aim === "enemy" || st.aim === "ally");
          const progress = Math.max(0, Math.min(1, (est - c.t0) / c.windup));
          const fallback = c.aim.target ? { x: c.aim.target.x, y: c.aim.target.y, r: c.aim.target.radius } : null;
          for (const s of windupShapes(st.shape, self, { x: c.aim.ax, y: c.aim.ay }, target ?? fallback, named)) {
            out(s, { color, look: c.look, opacity: 0.6 * fade * windupEaseIn(progress), progress, invalid: refused });
          }
          effect = true;
        }
        if (self && c.channel > 0 && est >= windEnd && est < windEnd + c.channel && (c.cutAt === null || est < c.cutAt)) {
          out({ kind: "ring", x: self.x, y: self.y, inner: self.r + 0.3, outer: self.r + 0.55 }, { color, look: "none", opacity: 0.7 * fade, progress: (est - windEnd) / c.channel, invalid: refused });
          effect = true;
        }
        for (const p of c.pieces) {
          if (est < p.start) continue;
          const drew = this.drawPiece(c, p, est, nowMs, decay, self, units, unitAt, color, fade, refused, out, renderTick);
          if (drew) {
            effect = true;
            object = true;
          }
        }
      }
      if (effect && !c.drawnEffect) {
        c.drawnEffect = true;
        report.effect.push(c.n);
      }
      if (object && !c.drawnObject) {
        c.drawnObject = true;
        report.object.push(c.n);
      }
    }
    return report;
  }

  private drawPiece(
    c: PredictedCast,
    p: Piece,
    est: number,
    nowMs: number,
    decay: number,
    self: { x: number; y: number; r: number } | null,
    units: DrawnUnit[],
    unitAt: (id: number) => { x: number; y: number; r: number } | null,
    color: number,
    fade: number,
    refused: boolean,
    out: (shape: HoloShape, style: HoloStyle, shot?: object) => void,
    renderTick?: number,
  ): boolean {
    switch (p.kind) {
      case "area": {
        p.startedMs ??= nowMs;
        const age = nowMs - p.startedMs;
        if (age >= AREA_MS) return false;
        out(p.shape, { color, look: c.look, opacity: 0.9 * (1 - age / AREA_MS) * fade, invalid: refused });
        return true;
      }
      case "zone": {
        if (est >= p.end) return false;
        p.offX *= decay;
        p.offY *= decay;
        const x = p.follow && self ? self.x : p.x + p.offX;
        const y = p.follow && self ? self.y : p.y + p.offY;
        if (p.mode === "telegraph") {
          const total = Math.max(1, p.end - p.start);
          out({ kind: "circle", x, y, radius: p.radius }, { color, look: c.look, opacity: 0.7 * fade, progress: Math.max(0, Math.min(1, (est - p.start) / total)), invalid: refused });
        } else {
          out({ kind: "circle", x, y, radius: p.radius }, { color, look: c.look, opacity: (p.mode === "trap" ? 0.45 : 0.6) * fade, invalid: refused });
        }
        return true;
      }
      case "homing": {
        if (p.endedMs !== null && nowMs - p.endedMs >= END_FADE_MS) return false;
        const t = unitAt(p.target);
        if (!p.started) {
          p.started = true;
          p.lastTick = est;
          if (self) {
            p.x = self.x;
            p.y = self.y;
          }
        }
        if (p.endedMs === null) {
          if (!t) {
            p.endedMs = nowMs;
          } else {
            const step = p.speed * Math.max(0, est - p.lastTick);
            const dx = t.x - p.x;
            const dy = t.y - p.y;
            const d = Math.sqrt(dx * dx + dy * dy);
            if (d - t.r <= step) {
              // Arrived: it fades at the unit's edge, without an impact (the hit is the server's).
              const k = Math.max(0, d - t.r * 0.6) / Math.max(1e-6, d);
              p.x += dx * k;
              p.y += dy * k;
              p.endedMs = nowMs;
            } else if (d > 1e-6) {
              p.x += (dx / d) * step;
              p.y += (dy / d) * step;
            }
          }
        }
        p.lastTick = est;
        const a = p.endedMs !== null ? 1 - (nowMs - p.endedMs) / END_FADE_MS : 1;
        const tx = t ? t.x - p.x : 1;
        const ty = t ? t.y - p.y : 0;
        const td = Math.sqrt(tx * tx + ty * ty) || 1;
        out({ kind: "bolt", x: p.x, y: p.y, dx: tx / td, dy: ty / td, width: 0.6 }, { color, look: c.look, opacity: Math.max(0, a) * fade, invalid: refused }, p);
        return true;
      }
      case "shot":
        return this.drawShot(c, p, est, nowMs, decay, self, units, unitAt, color, fade, refused, out, renderTick);
    }
  }

  private drawShot(
    c: PredictedCast,
    p: ShotPiece,
    est: number,
    nowMs: number,
    decay: number,
    self: { x: number; y: number; r: number } | null,
    units: DrawnUnit[],
    unitAt: (id: number) => { x: number; y: number; r: number } | null,
    color: number,
    fade: number,
    refused: boolean,
    out: (shape: HoloShape, style: HoloStyle, shot?: object) => void,
    renderTick?: number,
  ): boolean {
    p.offX *= decay;
    p.offY *= decay;
    if (Math.abs(p.offX) < 1e-3) p.offX = 0;
    if (Math.abs(p.offY) < 1e-3) p.offY = 0;
    const end = Math.min(p.range, p.wall);
    let d = Math.max(0, p.speed * (est - p.start));
    let returning = false;
    let rx = 0;
    let ry = 0;
    let renderPaced = false;
    if (renderTick !== undefined && p.stopsAtUnit && !p.returns && !refused) {
      const elapsedTicks = p.lastDrawMs > 0 ? Math.max(0, (nowMs - p.lastDrawMs) * this.opts.tickRate / 1000) : 0;
      p.lastDrawMs = nowMs;
      if (p.hitTick !== null) {
        if (renderTick >= p.hitTick) {
          p.endedMs ??= nowMs;
          return false;
        }
        const t = unitAt(p.hitTarget);
        const targetD = t
          ? Math.max(0, Math.min(end, (t.x - p.ox) * p.dx + (t.y - p.oy) * p.dy - t.r * 0.78))
          : Math.min(end, p.visualD ?? p.drawn);
        const cur = p.visualD ?? Math.min(p.drawn, targetD);
        const rem = Math.max(0.01, p.hitTick - renderTick - 0.35);
        const frac = elapsedTicks / (rem + elapsedTicks);
        d = cur + Math.max(0, targetD - cur) * frac;
        p.visualD = d;
        p.drawn = Math.max(p.drawn, d);
        renderPaced = true;
      } else if (p.endedMs === null) {
        const upcoming = this.firstUnit(p, 0, end, units, c.aim.team);
        if (upcoming) {
          const estHitRender = p.start + Math.max(this.opts.windowTicks, this.lead(c)) + upcoming.at / Math.max(1e-4, p.speed);
          const cur = p.visualD ?? Math.min(d, upcoming.at * 0.25);
          const rem = Math.max(1.5, estHitRender - renderTick);
          const frac = elapsedTicks / (rem + elapsedTicks);
          d = Math.min(upcoming.at, cur + Math.max(0, upcoming.at - cur) * frac);
          p.visualD = d;
          p.drawn = Math.max(p.drawn, d);
          renderPaced = true;
        } else if (p.visualD !== null) {
          const step = Math.max(p.speed * Math.max(elapsedTicks, 0.5), (Math.min(end, d) - p.visualD) * 0.35);
          d = Math.min(Math.min(end, d), p.visualD + Math.max(0, step));
          p.visualD = d;
          if (d >= end) {
            d = end;
            p.endedMs ??= nowMs;
          }
          p.drawn = Math.max(p.drawn, d);
          renderPaced = true;
        }
      }
    }
    if (p.returns && d > p.range && self) {
      // The way back leads to the drawn Operative.
      returning = true;
      const tip = this.shotPos(p, p.range);
      const back = d - p.range;
      const bx = self.x - tip.x;
      const by = self.y - tip.y;
      const bd = Math.sqrt(bx * bx + by * by);
      if (back >= bd) {
        if (p.endedMs === null) p.endedMs = nowMs;
        rx = self.x;
        ry = self.y;
      } else {
        rx = tip.x + (bx / bd) * back;
        ry = tip.y + (by / bd) * back;
      }
    }
    if (!returning && !renderPaced) {
      if (d >= end && !(p.returns && end >= p.range)) {
        d = end;
        if (p.endedMs === null) p.endedMs = nowMs;
      } else if (d >= end) {
        d = end;
      }
      // A shot that stops at the first unit waits where it would meet one.
      if (p.stopsAtUnit && p.held === null && p.endedMs === null && !refused) {
        const hit = this.firstUnit(p, p.drawn, d, units, c.aim.team);
        if (hit) {
          p.held = hit.at;
          p.heldUnit = hit.id;
          p.heldMs = nowMs;
        }
      }
      if (p.held !== null) d = Math.min(d, p.held);
      p.drawn = Math.max(p.drawn, d);
    }
    let alpha = 1;
    if (p.endedMs !== null) alpha = 1 - (nowMs - p.endedMs) / END_FADE_MS;
    if (p.held !== null) alpha = Math.min(alpha, 1 - (nowMs - p.heldMs) / END_FADE_MS);
    if (alpha <= 0) return false;
    const pos = returning ? { x: rx, y: ry } : this.shotPos(p, d);
    let dx = p.dx;
    let dy = p.dy;
    if (returning && self) {
      const bx = self.x - pos.x;
      const by = self.y - pos.y;
      const bd = Math.sqrt(bx * bx + by * by) || 1;
      dx = bx / bd;
      dy = by / bd;
    }
    out({ kind: "bolt", x: pos.x + p.offX, y: pos.y + p.offY, dx, dy, width: p.width }, { color, look: c.look, opacity: alpha * fade, invalid: refused }, p);
    return true;
  }

  /** The first unit the shot would touch between distances `from` and `to` (entry distance), or null. */
  private firstUnit(p: ShotPiece, from: number, to: number, units: DrawnUnit[], team: string): { id: number; at: number } | null {
    let best: { id: number; at: number } | null = null;
    const half = p.width / 2;
    for (const u of units) {
      if (p.passed.indexOf(u.id) >= 0 || !accepts(p.side, p.affects, team, u)) continue;
      const rx = u.x - p.ox;
      const ry = u.y - p.oy;
      const along = rx * p.dx + ry * p.dy;
      const across = Math.abs(rx * p.dy - ry * p.dx);
      const reach = half + u.radius;
      if (across > reach) continue;
      const entry = Math.max(0, along - Math.sqrt(reach * reach - across * across));
      if (along + u.radius < from || entry > to) continue;
      const at = Math.max(from, entry);
      if (!best || at < best.at) best = { id: u.id, at };
    }
    return best;
  }
}
