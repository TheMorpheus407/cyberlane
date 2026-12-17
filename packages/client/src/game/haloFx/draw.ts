// The pools HALO's kit adds to the substrate and the handful of calls his ability modules draw with, so each
// module reads as choreography (what appears where and when) and not as mesh parameters.
import type { HeroPoolSpec } from "../heroFx/heroKit.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { makeArcBandGeo, makeAutographGeo, makeBarRingGeo, makeBarRowGeo, makeDiscQuadGeo, makeSpotConeGeo, makeStripGeo } from "./geometries.ts";
import { HALO_RING_FRAG, HALO_WAVE_FRAG, RING, WAVE } from "./shaders.ts";
import { ARC, BARS, HALO_ARC_FRAG, HALO_BARS_FRAG, HALO_CODE_FRAG, HALO_SIGN_FRAG, HALO_SPOT_FRAG } from "./stageShaders.ts";

/** Cobalt, his own colour (`docs/characters/halo.md`); the second colour of every effect beside the team's. */
export const HALO_COBALT = 0x2f5bff;
/** Silver-white, the core of his lines and the colour of his sparks. */
export const HALO_SILVER = 0xe4ecff;

export const RING_BARS = 28;
export const ROW_BARS = 17;
/** Width of the arcs his arm and cable draw, as a share of their radius. */
const ARC_INNER = 0.8;
const ARC_SPAN = Math.PI * 0.9;
/** Tilt that turns a ground quad to face the match camera (pitch 52 degrees, looking toward -Z). */
const RING_FACE_CAMERA = ((90 - 52) * Math.PI) / 180;
/** How far standing rings turn toward a shot along the lane, radians. */
const RING_TURN = 0.5;
/** The substrate's shards are sized for SUDO's crystal splinters; his glints are small. */
const GLINT_SIZE = 0.6;
/** Width of the cable strip, metres, and how long a piece outlives the last frame that drew it. */
const CABLE_WIDTH = 0.15;
const CABLE_HOLD = 0.08;

export const HALO_POOLS: Readonly<Record<string, HeroPoolSpec>> = {
  "halo:wave": { geometry: makeStripGeo, fragment: HALO_WAVE_FRAG, count: 64, renderOrder: 8.9, noise: false },
  "halo:rings": { geometry: makeDiscQuadGeo, fragment: HALO_RING_FRAG, count: 30, renderOrder: 8.6, noise: false },
  "halo:bars": { geometry: () => makeBarRingGeo(RING_BARS), fragment: HALO_BARS_FRAG, count: 8, renderOrder: 8.8, noise: false },
  "halo:barRow": { geometry: () => makeBarRowGeo(ROW_BARS), fragment: HALO_BARS_FRAG, count: 6, renderOrder: 8.8, noise: false },
  "halo:spot": { geometry: () => makeSpotConeGeo(), fragment: HALO_SPOT_FRAG, count: 12, renderOrder: 8.4, noise: false },
  "halo:sign": { geometry: () => makeAutographGeo(), fragment: HALO_SIGN_FRAG, count: 4, renderOrder: 6.5, noise: false },
  "halo:arc": { geometry: () => makeArcBandGeo(ARC_SPAN, ARC_INNER), fragment: HALO_ARC_FRAG, count: 12, renderOrder: 8.85, noise: false },
  "halo:code": { geometry: makeStripGeo, fragment: HALO_CODE_FRAG, count: 4, renderOrder: 6.4, noise: false },
  "halo:cable": { geometry: makeStripGeo, fragment: HALO_ARC_FRAG, count: 24, renderOrder: 8.87, noise: false },
};

export interface Aim {
  ux: number;
  uy: number;
  /** Unit vector to the right of the aim. */
  nx: number;
  ny: number;
  /** Yaw of a mesh whose +Z runs along the aim. */
  yaw: number;
}

export function aimOf(dx: number, dy: number): Aim {
  const l = Math.hypot(dx, dy) || 1;
  const ux = dx / l;
  const uy = dy / l;
  return { ux, uy, nx: uy, ny: -ux, yaw: Math.atan2(ux, uy) };
}

export interface WaveOpts {
  mode?: number;
  /** Wave cycles per metre of the strip. */
  perMetre?: number;
  amp?: number;
  overtone?: number;
  /** Length of a pulse's packet as a share of the strip. */
  packet?: number;
  hdr?: number;
  /** Roll about the strip's axis; a quarter turn stands the wave upright. */
  roll?: number;
  /** Pitch of the strip: positive lifts its far end. */
  pitch?: number;
  tag?: number;
}

/** The sound-wave line from a point along `yaw`, `length` long and `width` across its swing. */
export function wave(kit: FxKit, now: number, life: number, x: number, h: number, z: number, yaw: number, length: number, width: number, teamHex: number, o: WaveOpts = {}): void {
  kit.emit("halo:wave", now, life, x, h, z, teamHex, HALO_COBALT, {
    sx0: width,
    sy0: 1,
    sz0: Math.max(0.05, length),
    ry: yaw,
    rx: -(o.pitch ?? 0),
    rz: o.roll ?? 0,
    p1: Math.max(1, length * (o.perMetre ?? 0.75)),
    p2: o.hdr ?? 1.15,
    p3: o.mode ?? WAVE.pluck,
    ex0: o.amp ?? 0.8,
    ex1: o.overtone ?? 1,
    ex2: o.packet ?? 0.45,
    tag: o.tag,
  });
}

export interface RingOpts {
  mode?: number;
  count?: number;
  /** Radius the rings start from as a share of `radius`. */
  from?: number;
  /** Span of wave fronts in radians, or progress 0..1. */
  span?: number;
  gapAt?: number;
  weight?: number;
  pool?: number;
  hdr?: number;
  /** Yaw of the forward axis (wave fronts on the ground) or of the facing (standing rings). */
  yaw?: number;
  /** Height above the ground of a ground ring. */
  h?: number;
  tag?: number;
  easePower?: number;
}

function ringConfig(radius: number, o: RingOpts): Parameters<FxKit["emit"]>[8] {
  const from = radius * (o.from ?? 1);
  return {
    sx0: from,
    sy0: 1,
    sz0: from,
    sx1: radius,
    sy1: 1,
    sz1: radius,
    ry: o.yaw ?? 0,
    p1: o.count ?? 3,
    p2: o.hdr ?? 1.1,
    p3: o.mode ?? RING.burst,
    ex0: o.span ?? 0,
    ex1: o.gapAt ?? 0.9,
    ex2: o.weight ?? 1,
    ex3: o.pool ?? 0,
    tag: o.tag,
    easePower: o.easePower,
  };
}

/** Concentric rings lying on the ground. */
export function groundRings(kit: FxKit, now: number, life: number, x: number, z: number, radius: number, teamHex: number, o: RingOpts = {}): void {
  kit.emit("halo:rings", now, life, x, o.h ?? 0.09, z, teamHex, HALO_COBALT, ringConfig(radius, o));
}

/**
 * Concentric rings standing in the air (a sound burst at a contact or a muzzle) for a shot along `yaw`. They face
 * the match camera and only turn a little toward the shot: rings that faced the shot squarely were edge-on, a
 * single line, for every shot along the lane.
 */
export function standingRings(kit: FxKit, now: number, life: number, x: number, h: number, z: number, yaw: number, radius: number, teamHex: number, o: RingOpts = {}): void {
  kit.emit("halo:rings", now, life, x, h, z, teamHex, HALO_COBALT, { ...ringConfig(radius, { ...o, yaw: Math.sin(yaw) * RING_TURN }), rx: RING_FACE_CAMERA });
}

export interface SpotOpts {
  held?: boolean;
  hdr?: number;
  /** Radius at the end of the life (a spot that narrows or opens). */
  radiusEnd?: number;
  /** Lean of the lamp end, radians about X and Z. */
  leanX?: number;
  leanZ?: number;
  /** 0..1, a lamp going out. */
  dim?: number;
  shafts?: number;
  tag?: number;
}

/** A follow-spot standing on the ground at `(x, z)`. */
export function spot(kit: FxKit, now: number, life: number, x: number, z: number, radius: number, height: number, teamHex: number, o: SpotOpts = {}): void {
  kit.emit("halo:spot", now, life, x, 0.02, z, teamHex, HALO_COBALT, {
    sx0: radius,
    sy0: height,
    sz0: radius,
    sx1: o.radiusEnd ?? radius,
    sz1: o.radiusEnd ?? radius,
    rx: o.leanX ?? 0,
    rz: o.leanZ ?? 0,
    p1: o.held ? 1 : 0,
    p2: o.hdr ?? 1.0,
    p3: o.shafts ?? 1,
    ex0: o.dim ?? 0,
    tag: o.tag,
    easePower: 2.0,
  });
}

export interface BarOpts {
  mode?: number;
  level?: number;
  hdr?: number;
  tag?: number;
  yaw?: number;
}

/** A ring of equaliser bars standing on the ground. */
export function barRing(kit: FxKit, now: number, life: number, x: number, z: number, radius: number, height: number, teamHex: number, o: BarOpts = {}): void {
  kit.emit("halo:bars", now, life, x, 0.03, z, teamHex, HALO_COBALT, {
    sx0: radius,
    sy0: height,
    sz0: radius,
    ry: o.yaw ?? 0,
    p1: RING_BARS,
    p2: o.hdr ?? 1.1,
    p3: o.mode ?? BARS.beat,
    ex0: o.level ?? 1,
    tag: o.tag,
  });
}

/** A row of equaliser bars, `halfWidth` to each side of `(x, z)`, standing on the ground as a waveform. */
export function barRow(kit: FxKit, now: number, life: number, x: number, z: number, halfWidth: number, height: number, teamHex: number, o: BarOpts = {}): void {
  kit.emit("halo:barRow", now, life, x, 0.03, z, teamHex, HALO_COBALT, {
    sx0: halfWidth,
    sy0: height,
    sz0: 1,
    ry: o.yaw ?? 0,
    p1: ROW_BARS,
    p2: o.hdr ?? 1.1,
    p3: o.mode ?? BARS.flatline,
    ex0: o.level ?? 1,
    ex1: 1,
    tag: o.tag,
  });
}

export interface ArcOpts {
  /** 1 sweeps from his left to his right, -1 the other way. */
  side?: 1 | -1;
  mode?: number;
  turns?: number;
  hdr?: number;
  /** Tilt of the arc's plane: the tip end rises by this angle. */
  bank?: number;
  /** How far the arc turns on during its life, radians. */
  swing?: number;
}

/** An arc of `radius` around `(x, z)` at height `h`, centred on `yaw`: the cable or a harmonic ribbon. */
export function arc(kit: FxKit, now: number, life: number, x: number, h: number, z: number, yaw: number, radius: number, teamHex: number, o: ArcOpts = {}): void {
  const side = o.side ?? 1;
  kit.emit("halo:arc", now, life, x, h, z, teamHex, HALO_COBALT, {
    sx0: side * radius * 0.9,
    sy0: 1,
    sz0: radius * 0.9,
    sx1: side * radius,
    sz1: radius,
    ry: yaw,
    rz: (o.bank ?? 0) * side,
    vry: (o.swing ?? 0) * side / Math.max(0.05, life),
    p1: o.turns ?? 18,
    p2: o.hdr ?? 1.15,
    p3: o.mode ?? ARC.cable,
    easePower: 3.0,
  });
}

/** Silver and cobalt glints thrown from a point: his sparks are stage glitter, never fire. */
export function glints(kit: FxKit, now: number, x: number, h: number, z: number, teamHex: number, count: number, speed: number, dir?: { x: number; y: number; z: number; coneSpread?: number }, size = 1): void {
  kit.sparks.burst(now, x, h, z, HALO_SILVER, teamHex, kit.scaledCount(count), speed, dir, size * GLINT_SIZE, 1.9);
}

/** A point in the world: x and z on the ground, y up. */
export interface Point3 {
  x: number;
  y: number;
  z: number;
}

/** How a strip has to be turned and stretched to run from `a` to `b`. */
export function spanOf(a: Point3, b: Point3): { yaw: number; pitch: number; length: number } {
  const dx = b.x - a.x;
  const dy = b.y - a.y;
  const dz = b.z - a.z;
  const flat = Math.hypot(dx, dz);
  return { yaw: Math.atan2(dx, dz), pitch: Math.atan2(dy, flat), length: Math.hypot(flat, dy) };
}

/** The sound-wave line between two points in the air (`wave` between a moving hand's last and present place). */
export function waveBetween(kit: FxKit, now: number, life: number, a: Point3, b: Point3, width: number, teamHex: number, o: WaveOpts = {}): void {
  const s = spanOf(a, b);
  wave(kit, now, life, a.x, a.y, a.z, s.yaw, s.length, width, teamHex, { ...o, pitch: s.pitch });
}

/**
 * One straight piece of the coiled cable from `a` to `b`, redrawn every frame under `tag`. `thick` 0..1 is how
 * much of the strip's width the cord fills: thin while it hangs slack, full when it is pulled taut.
 */
export function cablePiece(kit: FxKit, now: number, a: Point3, b: Point3, teamHex: number, tag: number, thick: number, hdr: number): void {
  const s = spanOf(a, b);
  if (s.length < 0.02) return;
  kit.emit("halo:cable", now, CABLE_HOLD, a.x, a.y, a.z, teamHex, HALO_COBALT, {
    sx0: CABLE_WIDTH,
    sy0: 1,
    sz0: s.length,
    ry: s.yaw,
    rx: -s.pitch,
    // Windings per metre stay the same however far the cable is stretched.
    p1: s.length * 26,
    p2: hdr,
    p3: ARC.cable,
    ex0: 1,
    ex1: 0.3 + 0.6 * Math.max(0, Math.min(1, thick)),
    tag,
  });
}
