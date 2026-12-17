// Pure pooled Uplink lifecycle tracker (channel progress, anticipation, break, departure, arrival).
// No DOM, no three.js, zero per-frame pool allocations; tested directly in node:test.
import { CAMERA_RELOCATE_THRESHOLD_M } from "./cameraFocus.ts";

export const MAX_UPLINK_CHANNELS = 10;
export const MAX_UPLINK_BURSTS = 24;

export const UPLINK_BREAK_LIFE_S = 0.44;
export const UPLINK_DEPART_LIFE_S = 0.56;
export const UPLINK_ARRIVE_LIFE_S = 0.74;
/** Final anticipation window before departure snap, capped as a share of short custom channels. */
export const UPLINK_ANTICIPATION_MAX_S = 0.45;

export interface UplinkUnitSample {
  id: number;
  figureId: string | null;
  teamColor: number;
  enemy: boolean;
  own: boolean;
  alive: boolean;
  x: number;
  y: number;
  channeling: boolean;
  /** True when the own Operative's channel was explicitly cut/interrupted this frame. */
  broken?: boolean;
  /** Exact channel length in seconds from the rules' Program definition. */
  totalSeconds: number;
  /** Remaining channel seconds from the rules (interpolated smoothly). */
  remainingSeconds: number;
}

export interface ActiveUplinkChannel {
  active: boolean;
  unitId: number;
  figureId: string | null;
  teamColor: number;
  enemy: boolean;
  own: boolean;
  x: number;
  y: number;
  totalSeconds: number;
  remainingSeconds: number;
  /** 0..1 channel completion derived from the rules' channel duration. */
  progress: number;
  /** 0..1 ramp during the final anticipation lock-in just before teleport. */
  anticipation: number;
  startedAt: number;
}

export type UplinkBurstKind = "break" | "depart" | "arrive";

export interface UplinkBurst {
  active: boolean;
  kind: UplinkBurstKind;
  unitId: number;
  figureId: string | null;
  teamColor: number;
  enemy: boolean;
  own: boolean;
  x: number;
  y: number;
  born: number;
  life: number;
  /** Channel progress at the moment of break (used to fracture the ring at its exact fill). */
  progressAtEnd: number;
}

export type UplinkTransitionKind = "start" | "break" | "depart" | "arrive";

export interface UplinkTransition {
  kind: UplinkTransitionKind;
  unitId: number;
  figureId: string | null;
  teamColor: number;
  enemy: boolean;
  own: boolean;
  x: number;
  y: number;
}

interface TrackedUnit {
  unitId: number;
  figureId: string | null;
  teamColor: number;
  enemy: boolean;
  own: boolean;
  x: number;
  y: number;
  progress: number;
  remainingSeconds: number;
  totalSeconds: number;
  startedAt: number;
  seenStamp: number;
}

function makeChannel(): ActiveUplinkChannel {
  return {
    active: false,
    unitId: 0,
    figureId: null,
    teamColor: 0xffffff,
    enemy: false,
    own: false,
    x: 0,
    y: 0,
    totalSeconds: 0,
    remainingSeconds: 0,
    progress: 0,
    anticipation: 0,
    startedAt: 0,
  };
}

function makeBurst(): UplinkBurst {
  return {
    active: false,
    kind: "depart",
    unitId: 0,
    figureId: null,
    teamColor: 0xffffff,
    enemy: false,
    own: false,
    x: 0,
    y: 0,
    born: 0,
    life: 0.4,
    progressAtEnd: 0,
  };
}

/** Computes the anticipation window length in seconds for a channel of `totalSeconds`. */
export function uplinkAnticipationWindow(totalSeconds: number): number {
  if (totalSeconds <= 0) return 0;
  return Math.min(UPLINK_ANTICIPATION_MAX_S, totalSeconds * 0.22);
}

export class UplinkTracker {
  readonly channels: readonly ActiveUplinkChannel[];
  readonly bursts: readonly UplinkBurst[];
  readonly transitions: UplinkTransition[] = [];
  private readonly tracked = new Map<number, TrackedUnit>();
  private readonly deadThisFrame = new Set<number>();
  private burstCursor = 0;
  private stamp = 0;
  readonly stats = { starts: 0, breaks: 0, departs: 0, arrives: 0 };

  constructor() {
    this.channels = Array.from({ length: MAX_UPLINK_CHANNELS }, makeChannel);
    this.bursts = Array.from({ length: MAX_UPLINK_BURSTS }, makeBurst);
  }

  /** Notes a confirmed unit death so a mid-channel disappearance reads as a break rather than fog exit. */
  noteDeath(unitId: number): void {
    this.deadThisFrame.add(unitId);
  }

  private spawnBurst(
    kind: UplinkBurstKind,
    now: number,
    unitId: number,
    figureId: string | null,
    teamColor: number,
    enemy: boolean,
    own: boolean,
    x: number,
    y: number,
    progressAtEnd: number,
  ): void {
    const slot = this.bursts[this.burstCursor++ % MAX_UPLINK_BURSTS];
    slot.active = true;
    slot.kind = kind;
    slot.unitId = unitId;
    slot.figureId = figureId;
    slot.teamColor = teamColor;
    slot.enemy = enemy;
    slot.own = own;
    slot.x = x;
    slot.y = y;
    slot.born = now;
    slot.life = kind === "break" ? UPLINK_BREAK_LIFE_S : kind === "depart" ? UPLINK_DEPART_LIFE_S : UPLINK_ARRIVE_LIFE_S;
    slot.progressAtEnd = progressAtEnd;
  }

  private emit(
    kind: UplinkTransitionKind,
    unitId: number,
    figureId: string | null,
    teamColor: number,
    enemy: boolean,
    own: boolean,
    x: number,
    y: number,
  ): void {
    this.transitions.push({ kind, unitId, figureId, teamColor, enemy, own, x, y });
    if (kind === "start") this.stats.starts++;
    else if (kind === "break") this.stats.breaks++;
    else if (kind === "depart") this.stats.departs++;
    else this.stats.arrives++;
  }

  /**
   * Updates active Uplink channels, expires completed bursts, and emits any start/break/depart/arrive transitions
   * observed this frame. Returns `this.transitions` (reused array; read before the next `update`).
   */
  update(now: number, samples: readonly UplinkUnitSample[]): readonly UplinkTransition[] {
    this.stamp++;
    this.transitions.length = 0;

    for (let i = 0; i < MAX_UPLINK_BURSTS; i++) {
      const b = this.bursts[i];
      if (b.active && now - b.born >= b.life) b.active = false;
    }

    let chCount = 0;
    for (const s of samples) {
      const prev = this.tracked.get(s.id);
      if (s.channeling && s.alive && !s.broken) {
        const total = Math.max(0.1, s.totalSeconds);
        const rem = Math.max(0, Math.min(total, s.remainingSeconds));
        const progress = Math.max(0, Math.min(1, 1 - rem / total));
        const antWin = uplinkAnticipationWindow(total);
        const anticipation = antWin > 1e-4 && rem <= antWin ? Math.max(0, Math.min(1, 1 - rem / antWin)) : 0;

        if (!prev) {
          this.tracked.set(s.id, {
            unitId: s.id,
            figureId: s.figureId,
            teamColor: s.teamColor,
            enemy: s.enemy,
            own: s.own,
            x: s.x,
            y: s.y,
            progress,
            remainingSeconds: rem,
            totalSeconds: total,
            startedAt: now,
            seenStamp: this.stamp,
          });
          this.emit("start", s.id, s.figureId, s.teamColor, s.enemy, s.own, s.x, s.y);
        } else {
          prev.figureId = s.figureId;
          prev.teamColor = s.teamColor;
          prev.x = s.x;
          prev.y = s.y;
          prev.progress = progress;
          prev.remainingSeconds = rem;
          prev.totalSeconds = total;
          prev.seenStamp = this.stamp;
        }

        if (chCount < MAX_UPLINK_CHANNELS) {
          const slot = this.channels[chCount++];
          slot.active = true;
          slot.unitId = s.id;
          slot.figureId = s.figureId;
          slot.teamColor = s.teamColor;
          slot.enemy = s.enemy;
          slot.own = s.own;
          slot.x = s.x;
          slot.y = s.y;
          slot.totalSeconds = total;
          slot.remainingSeconds = rem;
          slot.progress = progress;
          slot.anticipation = anticipation;
          slot.startedAt = prev ? prev.startedAt : now;
        }
      } else if (prev) {
        prev.seenStamp = this.stamp;
        const jumpDist = Math.hypot(s.x - prev.x, s.y - prev.y);
        if (s.alive && !s.broken && jumpDist > CAMERA_RELOCATE_THRESHOLD_M) {
          // Completed Uplink teleport observed at both departure and arrival spots.
          this.spawnBurst("depart", now, s.id, prev.figureId, prev.teamColor, prev.enemy, prev.own, prev.x, prev.y, 1);
          this.spawnBurst("arrive", now, s.id, s.figureId ?? prev.figureId, s.teamColor, s.enemy, s.own, s.x, s.y, 1);
          this.emit("depart", s.id, prev.figureId, prev.teamColor, prev.enemy, prev.own, prev.x, prev.y);
          this.emit("arrive", s.id, s.figureId ?? prev.figureId, s.teamColor, s.enemy, s.own, s.x, s.y);
        } else {
          // Channel interrupted by damage, crowd control, death, or owner's own order.
          this.spawnBurst("break", now, s.id, prev.figureId, prev.teamColor, prev.enemy, prev.own, prev.x, prev.y, prev.progress);
          this.emit("break", s.id, prev.figureId, prev.teamColor, prev.enemy, prev.own, prev.x, prev.y);
        }
        this.tracked.delete(s.id);
      }
    }

    for (let i = chCount; i < MAX_UPLINK_CHANNELS; i++) this.channels[i].active = false;

    // Units that disappeared from the visible set: an enemy finishing Uplink vanishes into fog right near zero remaining.
    for (const [id, prev] of this.tracked) {
      if (prev.seenStamp === this.stamp) continue;
      const died = this.deadThisFrame.has(id);
      if (died) {
        this.spawnBurst("break", now, id, prev.figureId, prev.teamColor, prev.enemy, prev.own, prev.x, prev.y, prev.progress);
        this.emit("break", id, prev.figureId, prev.teamColor, prev.enemy, prev.own, prev.x, prev.y);
      } else if (prev.remainingSeconds <= 0.35 || prev.progress >= 0.88) {
        this.spawnBurst("depart", now, id, prev.figureId, prev.teamColor, prev.enemy, prev.own, prev.x, prev.y, 1);
        this.emit("depart", id, prev.figureId, prev.teamColor, prev.enemy, prev.own, prev.x, prev.y);
      }
      this.tracked.delete(id);
    }

    this.deadThisFrame.clear();
    return this.transitions;
  }
}
