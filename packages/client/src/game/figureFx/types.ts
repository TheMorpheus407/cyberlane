// Pure types for per-Operative attack & cast visual signatures (no DOM, no three.js).
import type { FigureId } from "@cyberlane/protocol";

export type FigureFxId = FigureId;

/** The six Program delivery shapes that receive distinct cast gestures and effects. */
export type CastKind = "line" | "cone" | "circle" | "target" | "move" | "self";

export type AttackKind = "ranged" | "melee";

/** Projectile shader silhouette id (0..9, one per Operative). */
export type BoltStyleId = 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9;

/** SDF burst / impact motif drawn in Vfx's single instanced pass. */
export type BurstKind =
  | "spinner"
  | "slab"
  | "ringFlash"
  | "sawtooth"
  | "zigzag"
  | "wave"
  | "reticle"
  | "caliper"
  | "ovalPrism"
  | "gear";

/** Ribbon texture/edge pattern rendered in FigureFxRenderer's pooled ribbon pass. */
export type TrailStyle = 0 | 1 | 2 | 3 | 4 | 5;
// 0 = sleek tapered whip/ribbon, 1 = heavy stepped slab, 2 = jagged sawtooth/electric,
// 3 = crisp dotted/drafting technical line, 4 = harmonic sine/clockwork wave, 5 = saw blade (teeth on one edge)

/** How the motion-trail arc sweeps around the Operative at release. */
export type SweepMode = "overhead" | "horizontal" | "thrust" | "fan" | "slam" | "halo" | "dash";

export interface MuzzleAnchor {
  /** Bone or socket name inside the figure's GLB hierarchy that physically fires. */
  bone: string;
  /** Offset in bone-local glTF metres along the weapon/emitter axis. */
  localOffset: readonly [number, number, number];
  /** Optional secondary bone for paired accents (e.g. LUX's shoulder PIP camera pod). */
  secondaryBone?: string;
}

export interface MotionArcSpec {
  /** Bone tracked live in world space while the gesture plays. */
  bone: string;
  /** Lifetime of the ribbon after release (seconds). */
  duration: number;
  /** Ribbon half-width in metres (scaled for readability at 55 px match size). */
  width: number;
  style: TrailStyle;
  sweepMode: SweepMode;
  /** World-space reach radius of the sweeping arc (metres). */
  arcRadius: number;
  /** Nominal height of the sweep plane above ground (metres). */
  arcHeight: number;
  /** Angular span of the drawn gesture sweep (degrees). */
  arcSpanDeg: number;
  /** Lateral offset (+left / -right relative to facing) so the arc clears the torso at 52 deg pitch. */
  sideBias: number;
  /** When true, render the slash ribbon directly along the live world-space path of `bone` instead of a fixed analytic arc. */
  trackBone?: boolean;
  /** Maximum trail age fraction (0..1) during which live `trackBone` samples are appended (default `0.50`). */
  trackMaxAge?: number;
  /** Optional world-space height cap (metres) for live `trackBone` samples (default unclamped). */
  trackMaxHeight?: number;
  /** Minimum consecutive sample step length (metres) before `trackBone` reversal filtering activates (default `0.04`). */
  trackReversalMinStep?: number;
}

export interface MuzzleSpec {
  kind: BurstKind;
  scale: number;
  life: number;
  /** Optional burst fired simultaneously from `muzzle.secondaryBone` (e.g. LUX PIP flash). */
  secondaryBurst?: BurstKind;
}

export interface ShotSpec {
  styleId: BoltStyleId;
  /** World-space bolt length along flight direction (metres). */
  length: number;
  /** World-space bolt width perpendicular to flight direction (metres). */
  width: number;
  /** Tracer length behind the bolt (metres). */
  wakeLength: number;
  /** Tracer half-width (metres). */
  wakeWidth: number;
}

export interface ImpactSpec {
  kind: BurstKind;
  scale: number;
  life: number;
  ring: boolean;
}

export interface CastFxSpec {
  /** Gesture trail of the cast; left out for a figure whose own effect kit draws its strokes. */
  trail?: MotionArcSpec;
  burst: BurstKind;
  burstScale: number;
  life: number;
}

export interface PassiveFxSpec {
  /** Glow size on the muzzle bone when the charge passive is primed. */
  chargeScale: number;
  /** Ribbon style used for the jumping chain arc. */
  arcStyle: TrailStyle;
  /** Chain arc ribbon width (metres). */
  arcWidth: number;
  /** Lateral lightning/energy jitter amplitude (metres). */
  arcJitter: number;
}

export interface FigureFxProfile {
  readonly id: FigureFxId;
  /** Character's own subtle accent colour (never magenta rose or lime yellow, which belong to teams). */
  readonly accentHex: number;
  readonly muzzle: MuzzleAnchor;
  /** Gesture trails of the basic attacks; left out for a figure whose own effect kit draws its strokes. */
  readonly rangedTrail?: MotionArcSpec;
  readonly meleeTrail?: MotionArcSpec;
  readonly muzzleBurst: MuzzleSpec;
  readonly shot: ShotSpec;
  readonly impact: ImpactSpec;
  readonly casts: Readonly<Record<CastKind, CastFxSpec>>;
  readonly passive: PassiveFxSpec;
  readonly cueId: string;
}

/** 3D point in game world coordinates (x, h = vertical height, y = map z). */
export interface WorldPoint3 {
  x: number;
  h: number;
  y: number;
}

/** Pure view-model slot for one sweeping weapon/limb trail. */
export interface ActiveTrail {
  active: boolean;
  unitId: number;
  figureId: FigureFxId;
  teamColor: number;
  accentColor: number;
  style: TrailStyle;
  sweepMode: SweepMode;
  bone: string;
  width: number;
  arcRadius: number;
  arcHeight: number;
  arcSpanRad: number;
  sideBias: number;
  trackBone: boolean;
  trackMaxAge: number;
  trackMaxHeight: number;
  trackReversalMinStep: number;
  originX: number;
  originY: number;
  dirX: number;
  dirY: number;
  born: number;
  life: number;
  /** Live bone world positions sampled each frame (up to 10 points). */
  sampleCount: number;
  samplesX: Float32Array;
  samplesH: Float32Array;
  samplesY: Float32Array;
}

/** Pure view-model slot for an extra split-volley bolt leaving the same muzzle bone. */
export interface SplitBolt {
  active: boolean;
  figureId: FigureFxId;
  teamColor: number;
  sourceId: number;
  targetId: number;
  x: number;
  h: number;
  y: number;
  dx: number;
  dy: number;
  targetX: number;
  targetH: number;
  targetY: number;
  born: number;
  duration: number;
  travel: number;
  length: number;
  width: number;
}

/** Pure view-model slot for a multi-hop jumping chain arc between struck enemies. */
export interface ChainArc {
  active: boolean;
  figureId: FigureFxId;
  teamColor: number;
  accentColor: number;
  style: TrailStyle;
  width: number;
  jitter: number;
  seed: number;
  born: number;
  life: number;
  hopCount: number;
  hopsX: Float32Array;
  hopsH: Float32Array;
  hopsY: Float32Array;
}

/** Pure view-model entry for a weapon charge glow building on an Operative's muzzle bone. */
export interface WeaponCharge {
  unitId: number;
  figureId: FigureFxId;
  teamColor: number;
  accentColor: number;
  bone: string;
  /** Charge fill in 0..1; 1 = primed to release a jumping arc on next basic attack. */
  level: number;
  scale: number;
  updatedAt: number;
}
