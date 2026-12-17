// Pure pooled state machine for per-Operative weapon/limb trails and facade over passive hooks.
// No DOM, no three.js, zero heap allocation per shot after construction.
import { figureFxOf } from "./catalog.ts";
import { PassiveFxState, type BasicAttackEventInput, type PassiveTarget } from "./passives.ts";
import {
  createTrailPool,
  MAX_CHAIN_ARCS,
  MAX_CHAIN_HOPS,
  MAX_SPLIT_BOLTS,
  MAX_TRAIL_SAMPLES,
  MAX_TRAILS,
} from "./pools.ts";
import type {
  ActiveTrail,
  AttackKind,
  CastKind,
  ChainArc,
  FigureFxId,
  MotionArcSpec,
  SplitBolt,
  WeaponCharge,
  WorldPoint3,
} from "./types.ts";

export { MAX_CHAIN_ARCS, MAX_CHAIN_HOPS, MAX_SPLIT_BOLTS, MAX_TRAIL_SAMPLES, MAX_TRAILS };
export type { BasicAttackEventInput, PassiveTarget };

export class FigureFxPlanner {
  readonly trails: readonly ActiveTrail[];
  readonly passives = new PassiveFxState();
  readonly splitBolts: readonly SplitBolt[];
  readonly chainArcs: readonly ChainArc[];
  readonly charges: Map<number, WeaponCharge>;
  private trailCursor = 0;
  readonly stats = { trails: 0, splitBolts: 0, chainArcs: 0, chargeUpdates: 0 };

  constructor() {
    this.trails = createTrailPool();
    this.splitBolts = this.passives.splitBolts;
    this.chainArcs = this.passives.chainArcs;
    this.charges = this.passives.charges;
  }

  /** Starts a weapon/limb motion trail for a basic attack (ranged or melee), optionally varying sweep per combo step. */
  startAttackTrail(
    now: number,
    unitId: number,
    figureId: string | null,
    kind: AttackKind,
    teamColor: number,
    originX: number,
    originY: number,
    dirX: number,
    dirY: number,
    initialBonePos?: WorldPoint3 | null,
    comboStep = 0,
  ): ActiveTrail | null {
    const profile = figureFxOf(figureId);
    if (!profile) return null;
    let spec = kind === "melee" ? profile.meleeTrail : profile.rangedTrail;
    if (!spec) return null;
    if (profile.id === "sudo" && kind === "ranged" && comboStep > 0) {
      if (comboStep % 3 === 1) {
        // Combo Hit 2: sleek horizontal left-flank cross-body sidewinder whip matching the live tail arc.
        spec = { ...spec, sweepMode: "horizontal", sideBias: 0.38, arcHeight: 1.08, arcRadius: 0.94, arcSpanDeg: 145, width: 0.10, duration: 0.28 };
      } else if (comboStep % 3 === 2) {
        // Combo Hit 3: sleek curved overhead-to-front finisher arc kept cleanly below her health bar.
        spec = { ...spec, sweepMode: "slam", sideBias: -0.14, arcHeight: 1.38, arcRadius: 0.98, arcSpanDeg: 150, width: 0.11, duration: 0.30 };
      }
    } else if (profile.id === "sudo" && kind === "melee" && comboStep % 2 === 1) {
      spec = { ...spec, sweepMode: "slam", sideBias: 0.22, arcHeight: 1.20, arcRadius: 0.98, arcSpanDeg: 142, width: 0.115 };
    }
    return this.allocTrail(now, unitId, profile.id, teamColor, profile.accentHex, spec, originX, originY, dirX, dirY, initialBonePos);
  }

  /** Starts a figure-specific cast motion trail for one of the six Program shapes. */
  startCastTrail(
    now: number,
    unitId: number,
    figureId: string | null,
    castKind: CastKind,
    teamColor: number,
    originX: number,
    originY: number,
    dirX: number,
    dirY: number,
    initialBonePos?: WorldPoint3 | null,
  ): ActiveTrail | null {
    const profile = figureFxOf(figureId);
    if (!profile) return null;
    const spec = profile.casts[castKind].trail;
    if (!spec) return null;
    return this.allocTrail(now, unitId, profile.id, teamColor, profile.accentHex, spec, originX, originY, dirX, dirY, initialBonePos);
  }

  private allocTrail(
    now: number,
    unitId: number,
    figureId: FigureFxId,
    teamColor: number,
    accentColor: number,
    spec: MotionArcSpec,
    originX: number,
    originY: number,
    dirX: number,
    dirY: number,
    initialBonePos?: WorldPoint3 | null,
  ): ActiveTrail {
    const slot = this.trails[this.trailCursor++ % MAX_TRAILS];
    const len = Math.hypot(dirX, dirY);
    slot.active = true;
    slot.unitId = unitId;
    slot.figureId = figureId;
    slot.teamColor = teamColor;
    slot.accentColor = accentColor;
    slot.style = spec.style;
    slot.sweepMode = spec.sweepMode;
    slot.bone = spec.bone;
    slot.width = spec.width;
    slot.arcRadius = spec.arcRadius;
    slot.arcHeight = spec.arcHeight;
    slot.arcSpanRad = (spec.arcSpanDeg * Math.PI) / 180;
    slot.sideBias = spec.sideBias;
    slot.trackBone = Boolean(spec.trackBone);
    slot.trackMaxAge = spec.trackMaxAge ?? 0.50;
    slot.trackMaxHeight = spec.trackMaxHeight ?? Infinity;
    slot.trackReversalMinStep = spec.trackReversalMinStep ?? 0.04;
    slot.originX = originX;
    slot.originY = originY;
    slot.dirX = len > 1e-4 ? dirX / len : 0;
    slot.dirY = len > 1e-4 ? dirY / len : 1;
    slot.born = now;
    slot.life = spec.duration;
    slot.sampleCount = 0;
    if (initialBonePos) this.pushSample(slot, initialBonePos.x, initialBonePos.h, initialBonePos.y);
    this.stats.trails++;
    return slot;
  }

  /** Appends a live world-space bone sample to an active trail if it moved enough to avoid degenerate tangents. */
  pushSample(slot: ActiveTrail, x: number, h: number, y: number): void {
    const n = slot.sampleCount;
    if (n > 0) {
      const dx = x - slot.samplesX[n - 1];
      const dh = h - slot.samplesH[n - 1];
      const dy = y - slot.samplesY[n - 1];
      const minSq = slot.figureId === "sudo" ? 0.0025 : slot.trackBone ? 0.0016 : 0.0004;
      if (dx * dx + dh * dh + dy * dy < minSq) return;
    }
    if (n < MAX_TRAIL_SAMPLES) {
      slot.samplesX[n] = x;
      slot.samplesH[n] = h;
      slot.samplesY[n] = y;
      slot.sampleCount = n + 1;
    } else {
      for (let i = 1; i < MAX_TRAIL_SAMPLES; i++) {
        slot.samplesX[i - 1] = slot.samplesX[i];
        slot.samplesH[i - 1] = slot.samplesH[i];
        slot.samplesY[i - 1] = slot.samplesY[i];
      }
      slot.samplesX[MAX_TRAIL_SAMPLES - 1] = x;
      slot.samplesH[MAX_TRAIL_SAMPLES - 1] = h;
      slot.samplesY[MAX_TRAIL_SAMPLES - 1] = y;
    }
  }

  /** Named Passive Hook 1: Split Volley extra bolts leaving from the same muzzle bone. */
  triggerSplitVolley(
    now: number,
    sourceId: number,
    figureId: string | null,
    teamColor: number,
    muzzle: WorldPoint3,
    extraTargets: readonly PassiveTarget[],
    projectileSpeed = 25,
  ): number {
    return this.passives.triggerSplitVolley(now, sourceId, figureId, teamColor, muzzle, extraTargets, this.stats, projectileSpeed);
  }

  /** Named Passive Hook 2a: Charged Weapon Glow on the firing bone (0..1). */
  setWeaponCharge(now: number, unitId: number, figureId: string | null, teamColor: number, level: number): void {
    this.passives.setWeaponCharge(now, unitId, figureId, teamColor, level, this.stats);
  }

  /** Named Passive Hook 2b: Jumping Chain Arc connecting struck enemies. */
  triggerChainArc(
    now: number,
    figureId: string | null,
    teamColor: number,
    hops: readonly WorldPoint3[],
    life = 0.28,
  ): ChainArc | null {
    return this.passives.triggerChainArc(now, figureId, teamColor, hops, this.stats, life);
  }

  /** Event-driven adapter for today's basic-attack events. */
  observeBasicAttack(input: BasicAttackEventInput, secondaryTargetPos?: PassiveTarget | null): void {
    this.passives.observeBasicAttack(input, this.stats, secondaryTargetPos);
  }

  /** Event-driven adapter for today's basic-attack damage events. */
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
  ): boolean {
    return this.passives.observeBasicDamage(now, tick, attackerId, figureId, teamColor, targetId, x, h, y, this.stats);
  }

  /** Advances trail lifetimes and delegates passive stepping. */
  update(now: number, dt: number): void {
    for (let i = 0; i < MAX_TRAILS; i++) {
      const tr = this.trails[i];
      if (tr.active && now - tr.born >= tr.life) tr.active = false;
    }
    this.passives.update(now, dt);
  }
}
