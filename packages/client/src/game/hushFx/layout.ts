// Where HUSH's shapes stand and when they act: the row of five flames, the slabs of a procession and of his wake,
// the swing of the door leaves, the weight of each step of his combos. Pure logic (no three.js), tested in
// `packages/client/test/hushFx.test.ts`.

/** His emblem is a row of five candle flames; every row in the kit has this many. */
export const FLAME_COUNT = 5;

export interface Aim {
  ux: number;
  uy: number;
  /** Unit vector to the caster's right on the ground. */
  nx: number;
  ny: number;
  /** Yaw of a mesh whose +Z runs along the aim. */
  yaw: number;
}

export function aimOf(dx: number, dy: number): Aim {
  const l = Math.hypot(dx, dy);
  const ux = l > 1e-6 ? dx / l : 1;
  const uy = l > 1e-6 ? dy / l : 0;
  return { ux, uy, nx: uy, ny: -ux, yaw: Math.atan2(ux, uy) };
}

/** Yaw of an upright quad whose +X (its long side, or a leaf's free edge) points along a ground direction. */
export function yawAlong(dirX: number, dirZ: number): number {
  return Math.atan2(-dirZ, dirX);
}

export interface GroundPoint {
  x: number;
  z: number;
}

/** Five points on a line through (`cx`, `cz`) along (`ax`, `az`), `spacing` apart, the middle one on the centre. */
export function flameRow(cx: number, cz: number, ax: number, az: number, spacing: number): GroundPoint[] {
  const l = Math.hypot(ax, az) || 1;
  const mid = (FLAME_COUNT - 1) / 2;
  return Array.from({ length: FLAME_COUNT }, (_, i) => ({ x: cx + (ax / l) * (i - mid) * spacing, z: cz + (az / l) * (i - mid) * spacing }));
}

export type FlameOrder = "together" | "inOrder" | "outsideIn";

/**
 * Share of a row's sequence (0..1) at which flame `i` acts: all at once, one after the other from the first,
 * or from both ends toward the middle.
 */
export function flameTurn(i: number, order: FlameOrder): number {
  if (order === "together") return 0;
  if (order === "inOrder") return i / (FLAME_COUNT - 1);
  const mid = (FLAME_COUNT - 1) / 2;
  return 1 - Math.abs(i - mid) / mid;
}

/** How many of the five lights are lit at a progress of 0..1; the first is lit from the start, all five at the end. */
export function litCount(progress: number): number {
  const p = Math.min(1, Math.max(0, progress));
  return Math.min(FLAME_COUNT, 1 + Math.floor(p * FLAME_COUNT));
}

export interface StrikeWeight {
  heavy: boolean;
  /** Size of the strike's shapes against the first step. */
  scale: number;
  /** Number of steps of the slab ribbon behind the forearm. */
  steps: number;
  /** Slide of his body against the shot, metres. */
  recoil: number;
  /** Hit-stop on the struck unit, seconds. */
  hitStop: number;
}

/** The ranged combo has three steps and the third is the heavy one; the melee combo has two and the second is. */
export function strikeWeight(comboStep: number, melee: boolean): StrikeWeight {
  const step = melee ? comboStep % 2 : comboStep % 3;
  const heavy = melee ? step === 1 : step === 2;
  if (melee) return { heavy, scale: heavy ? 1.3 : 1.0, steps: heavy ? 5 : 4, recoil: 0, hitStop: heavy ? 0.06 : 0.045 };
  return { heavy, scale: heavy ? 1.35 : 1.0 + 0.08 * step, steps: 3 + step, recoil: heavy ? 0.08 : 0.045, hitStop: heavy ? 0.055 : 0.03 };
}

/** Distances from the caster at which the slabs of a line cast stand, the first a pace in front of him. */
export function procession(length: number, pitch = 0.95): number[] {
  const first = 1.1;
  const n = Math.max(1, Math.floor((Math.max(length, first) - first) / pitch) + 1);
  return Array.from({ length: n }, (_, i) => first + i * pitch);
}

/** Height of the `i`-th slab of his wake: tall where he broke through, stepping down behind him. */
export function wakeSlabHeight(i: number): number {
  return Math.max(0.9, 2.1 - 0.3 * (i % 5));
}

export interface LeafSwing {
  /** Yaw at which the leaf starts (the leaves crossed in front of him) and at which it stands open. */
  from: number;
  to: number;
}

/**
 * A door leaf hinged at the caster: it starts crossed a little past the aim and opens to the edge of the cone on
 * its side (`side` +1 = his right, -1 = his left).
 */
export function leafSwing(aimYaw: number, halfAngleRad: number, side: 1 | -1): LeafSwing {
  // A leaf's +X lies along the aim at yaw - 90° and along his right at yaw: opening to the right raises the yaw.
  const along = aimYaw - Math.PI / 2;
  return { from: along - side * 0.14, to: along + side * halfAngleRad };
}

/** `n` points evenly on a circle of radius `r`, the first straight behind the centre as the camera sees it. */
export function rimPoints(cx: number, cz: number, r: number, n: number): GroundPoint[] {
  return Array.from({ length: n }, (_, i) => {
    const a = -Math.PI / 2 + (i / n) * Math.PI * 2;
    return { x: cx + Math.cos(a) * r, z: cz + Math.sin(a) * r };
  });
}
