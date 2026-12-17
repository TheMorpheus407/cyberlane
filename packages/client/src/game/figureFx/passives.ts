// Pure pooled state machine for the two upcoming attack passives:
// (1) Split Volley extra bolts leaving from the same muzzle bone;
// (2) Charged weapon glow on the firing bone + jumping chain arc across struck enemies.
// No DOM, no three.js, zero heap allocation per shot after construction.
import { figureFxOf } from "./catalog.ts";
import {
  createChainArcPool,
  createSplitBoltPool,
  MAX_CHAIN_ARCS,
  MAX_CHAIN_HOPS,
  MAX_SPLIT_BOLTS,
} from "./pools.ts";
import type { ChainArc, SplitBolt, WeaponCharge, WorldPoint3 } from "./types.ts";

const CHARGE_DECAY_S = 8.0;

/** Target snapshot passed into passive hooks so extra bolts and chain arcs stay pure and testable. */
export interface PassiveTarget {
  id: number;
  x: number;
  h: number;
  y: number;
}

/** Optional basic-attack passive configuration driven from today's events or explicit rule events. */
export interface BasicAttackEventInput {
  now: number;
  tick: number;
  unitId: number;
  figureId: string | null;
  teamColor: number;
  muzzle: WorldPoint3;
  primaryTargetId: number | null;
  /** Optional explicit extra targets (from a future split-volley rule event). */
  extraTargets?: readonly PassiveTarget[];
  /** Optional explicit chain-jump hops (from a future charged-arc rule event). */
  chainTargets?: readonly PassiveTarget[];
}

interface RecentShot {
  tick: number;
  targetId: number | null;
}

interface RecentHit {
  tick: number;
  x: number;
  h: number;
  y: number;
  targetId: number;
}

export interface PassiveStats {
  splitBolts: number;
  chainArcs: number;
  chargeUpdates: number;
}

export class PassiveFxState {
  readonly splitBolts: readonly SplitBolt[];
  readonly chainArcs: readonly ChainArc[];
  readonly charges = new Map<number, WeaponCharge>();
  private boltCursor = 0;
  private arcCursor = 0;
  private arcSeed = 1;
  private readonly recentShot = new Map<number, RecentShot>();
  private readonly recentHit = new Map<number, RecentHit>();

  constructor() {
    this.splitBolts = createSplitBoltPool();
    this.chainArcs = createChainArcPool();
  }

  /** Spawns pooled extra bolts leaving from the exact same muzzle bone toward each extra target. */
  triggerSplitVolley(
    now: number,
    sourceId: number,
    figureId: string | null,
    teamColor: number,
    muzzle: WorldPoint3,
    extraTargets: readonly PassiveTarget[],
    stats: PassiveStats,
    projectileSpeed = 25,
  ): number {
    const profile = figureFxOf(figureId);
    if (!profile || extraTargets.length === 0) return 0;
    let spawned = 0;
    for (const t of extraTargets) {
      const slot = this.splitBolts[this.boltCursor++ % MAX_SPLIT_BOLTS];
      const dx = t.x - muzzle.x;
      const dy = t.y - muzzle.y;
      const dist = Math.hypot(dx, dy) || 1;
      slot.active = true;
      slot.figureId = profile.id;
      slot.teamColor = teamColor;
      slot.sourceId = sourceId;
      slot.targetId = t.id;
      slot.x = muzzle.x;
      slot.h = muzzle.h;
      slot.y = muzzle.y;
      slot.dx = dx / dist;
      slot.dy = dy / dist;
      slot.targetX = t.x;
      slot.targetH = t.h;
      slot.targetY = t.y;
      slot.born = now;
      slot.duration = Math.max(0.08, Math.min(0.65, dist / Math.max(8, projectileSpeed)));
      slot.travel = 0;
      slot.length = profile.shot.length * 0.86;
      slot.width = profile.shot.width * 0.84;
      stats.splitBolts++;
      spawned++;
    }
    return spawned;
  }

  /** Sets or clears the luminous charge building on an Operative's muzzle bone (0..1). */
  setWeaponCharge(
    now: number,
    unitId: number,
    figureId: string | null,
    teamColor: number,
    level: number,
    stats: PassiveStats,
  ): void {
    const profile = figureFxOf(figureId);
    if (!profile) return;
    const clamped = Math.max(0, Math.min(1, level));
    if (clamped <= 0.01) {
      this.charges.delete(unitId);
      return;
    }
    const existing = this.charges.get(unitId);
    if (existing) {
      existing.level = clamped;
      existing.teamColor = teamColor;
      existing.updatedAt = now;
    } else {
      this.charges.set(unitId, {
        unitId,
        figureId: profile.id,
        teamColor,
        accentColor: profile.accentHex,
        bone: profile.muzzle.bone,
        level: clamped,
        scale: profile.passive.chargeScale,
        updatedAt: now,
      });
    }
    stats.chargeUpdates++;
  }

  /** Draws an energy arc jumping from the muzzle or primary target across chained enemies. */
  triggerChainArc(
    now: number,
    figureId: string | null,
    teamColor: number,
    hops: readonly WorldPoint3[],
    stats: PassiveStats,
    life = 0.28,
  ): ChainArc | null {
    const profile = figureFxOf(figureId);
    if (!profile || hops.length < 2) return null;
    const slot = this.chainArcs[this.arcCursor++ % MAX_CHAIN_ARCS];
    const count = Math.min(MAX_CHAIN_HOPS, hops.length);
    slot.active = true;
    slot.figureId = profile.id;
    slot.teamColor = teamColor;
    slot.accentColor = profile.accentHex;
    slot.style = profile.passive.arcStyle;
    slot.width = profile.passive.arcWidth;
    slot.jitter = profile.passive.arcJitter;
    slot.seed = (this.arcSeed = (this.arcSeed * 1664525 + 1013904223) >>> 0) / 0xffffffff;
    slot.born = now;
    slot.life = life;
    slot.hopCount = count;
    for (let i = 0; i < count; i++) {
      slot.hopsX[i] = hops[i].x;
      slot.hopsH[i] = hops[i].h;
      slot.hopsY[i] = hops[i].y;
    }
    stats.chainArcs++;
    return slot;
  }

  /** Routes same-tick multi-target basic attacks through Split Volley and explicit chain hops through Chain Arc. */
  observeBasicAttack(input: BasicAttackEventInput, stats: PassiveStats, secondaryTargetPos?: PassiveTarget | null): void {
    const prev = this.recentShot.get(input.unitId);
    if (input.extraTargets && input.extraTargets.length > 0) {
      this.triggerSplitVolley(input.now, input.unitId, input.figureId, input.teamColor, input.muzzle, input.extraTargets, stats);
    } else if (prev && Math.abs(input.tick - prev.tick) <= 1 && prev.targetId !== input.primaryTargetId && secondaryTargetPos) {
      this.triggerSplitVolley(input.now, input.unitId, input.figureId, input.teamColor, input.muzzle, [secondaryTargetPos], stats);
    }
    this.recentShot.set(input.unitId, { tick: input.tick, targetId: input.primaryTargetId });
    if (input.chainTargets && input.chainTargets.length >= 2) {
      this.triggerChainArc(input.now, input.figureId, input.teamColor, input.chainTargets, stats);
      this.charges.delete(input.unitId);
    }
  }

  /** Connects same-tick multi-target basicAttack hits with a jumping chain arc and consumes primed charge. */
  observeBasicDamage(
    now: number,
    tick: number,
    attackerId: number,
    figureId: string | null,
    teamColor: number,
    targetId: number,
    x: number,
    h: number,
    y: number,
    stats: PassiveStats,
  ): boolean {
    const prev = this.recentHit.get(attackerId);
    let chained = false;
    if (prev && Math.abs(tick - prev.tick) <= 1 && prev.targetId !== targetId) {
      this.triggerChainArc(now, figureId, teamColor, [{ x: prev.x, h: prev.h, y: prev.y }, { x, h, y }], stats);
      this.charges.delete(attackerId);
      chained = true;
    }
    this.recentHit.set(attackerId, { tick, x, h, y, targetId });
    return chained;
  }

  /** Advances split bolts, expires finished chain arcs, and clears stale weapon charges. */
  update(now: number, dt: number): void {
    for (let i = 0; i < MAX_SPLIT_BOLTS; i++) {
      const b = this.splitBolts[i];
      if (!b.active) continue;
      const t = (now - b.born) / b.duration;
      if (t >= 1) {
        b.active = false;
        continue;
      }
      const step = dt / b.duration;
      const dx = b.targetX - b.x;
      const dh = b.targetH - b.h;
      const dy = b.targetY - b.y;
      const rem = Math.max(0.05, 1 - t);
      const frac = Math.min(1, step / rem);
      b.x += dx * frac;
      b.h += dh * frac;
      b.y += dy * frac;
      b.travel += Math.hypot(dx * frac, dy * frac);
    }
    for (let i = 0; i < MAX_CHAIN_ARCS; i++) {
      const a = this.chainArcs[i];
      if (a.active && now - a.born >= a.life) a.active = false;
    }
    for (const [uid, ch] of this.charges) {
      if (now - ch.updatedAt > CHARGE_DECAY_S) this.charges.delete(uid);
    }
  }
}
