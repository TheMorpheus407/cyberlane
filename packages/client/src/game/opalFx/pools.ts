// OPAL's own pooled shapes on the shared effect substrate, her colours, and the few helpers every ability of
// hers uses (aim frame, mist dots, the oval mirror frame).
import type { HeroPoolSpec } from "../heroFx/heroKit.ts";
import type { FxKit, FxMeshConfig } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { makeCaseGeo, makeGroundDiscGeo, makeOvalDiscGeo, makeOvalFrameGeo, makeRibbonGeo, makeSeamGeo, makeSectorGeo, makeSpearGeo } from "./geometries.ts";
import { OPAL_CASE_FRAG, OPAL_GROUND_FRAG, OPAL_LINE_FRAG, OPAL_MIRROR_FRAG, OPAL_SECTOR_FRAG, OPAL_SPEAR_FRAG } from "./shaders.ts";

/** `docs/characters/opal.md`: pearl and lilac, with white; the opal's fire adds ice blue and blush. */
export const PEARL = 0xf3eeff;
export const LILAC = 0xc7b2ff;
export const ICE = 0xbfe4ff;
export const BLUSH = 0xffd0e8;

export const POOL = {
  frame: "opal:frame",
  mirror: "opal:mirror",
  spear: "opal:spear",
  plane: "opal:plane",
  blade: "opal:blade",
  ribbon: "opal:ribbon",
  seam: "opal:seam",
  case: "opal:case",
  ground: "opal:ground",
} as const;

/** Half the angle of the melee cut's sector and of the cone's mist blade. */
export const PLANE_HALF_ANGLE = 1.15;
export const BLADE_HALF_ANGLE = 0.16;
/**
 * Backward lean of an oval that stands free and faces the match camera. The camera looks down at 52 degrees,
 * which squeezes an upright oval into a circle; leaned back it reads as the tall oval it is.
 */
export const CAMERA_LEAN = -0.6;

/** Values of `p3` for the line shader. */
export const LINE = { whole: 0, drawn: 1, closing: 2 } as const;
/** Values of `p1` for the ground shader. */
export const GROUND = { mist: 0, seal: 1, uplink: 2 } as const;

/** The pools her kit declares (`HeroFxKit.pools`); built only in matches she plays in. */
export const OPAL_POOLS: Readonly<Record<string, HeroPoolSpec>> = {
  [POOL.ground]: { geometry: () => makeGroundDiscGeo(), fragment: OPAL_GROUND_FRAG, count: 10, renderOrder: 6.4, noise: true, groundFade: true },
  [POOL.case]: { geometry: () => makeCaseGeo(), fragment: OPAL_CASE_FRAG, count: 6, renderOrder: 8.4, noise: false },
  [POOL.mirror]: { geometry: () => makeOvalDiscGeo(), fragment: OPAL_MIRROR_FRAG, count: 8, renderOrder: 8.6, noise: false },
  [POOL.plane]: { geometry: () => makeSectorGeo(PLANE_HALF_ANGLE), fragment: OPAL_SECTOR_FRAG, count: 8, renderOrder: 8.7, noise: true },
  [POOL.blade]: { geometry: () => makeSectorGeo(BLADE_HALF_ANGLE, 0.12, 12), fragment: OPAL_SECTOR_FRAG, count: 8, renderOrder: 8.7, noise: true },
  [POOL.ribbon]: { geometry: () => makeRibbonGeo(), fragment: OPAL_LINE_FRAG, count: 16, renderOrder: 8.8, noise: false },
  [POOL.seam]: { geometry: () => makeSeamGeo(), fragment: OPAL_LINE_FRAG, count: 14, renderOrder: 8.85, noise: false },
  [POOL.frame]: { geometry: () => makeOvalFrameGeo(), fragment: OPAL_LINE_FRAG, count: 22, renderOrder: 8.9, noise: false },
  [POOL.spear]: { geometry: () => makeSpearGeo(), fragment: OPAL_SPEAR_FRAG, count: 14, renderOrder: 8.95, noise: false },
};

export interface Aim {
  ux: number;
  uy: number;
  /** Unit vector to the caster's right. */
  nx: number;
  ny: number;
  yaw: number;
}

export function aimOf(dx: number, dy: number): Aim {
  const l = Math.hypot(dx, dy) || 1;
  const ux = dx / l;
  const uy = dy / l;
  return { ux, uy, nx: uy, ny: -ux, yaw: Math.atan2(ux, uy) };
}

/** Floating mist dots: small pale points that hang and drift, in the opal's three tints. */
export function mist(fx: FxKit, now: number, x: number, h: number, z: number, vx: number, vz: number, count: number, spread: number, life = 0.7): void {
  for (let i = 0; i < fx.scaledCount(count); i++) {
    const hex = i % 3 === 0 ? ICE : i % 3 === 1 ? BLUSH : PEARL;
    fx.sparks.emit(
      now,
      SparkKind.Ember,
      x + (Math.random() - 0.5) * spread,
      h + (Math.random() - 0.5) * spread * 0.6,
      z + (Math.random() - 0.5) * spread,
      vx * (0.5 + Math.random() * 0.7) + (Math.random() - 0.5) * 0.5,
      0.1 + Math.random() * 0.35,
      vz * (0.5 + Math.random() * 0.7) + (Math.random() - 0.5) * 0.5,
      hex,
      0.08 + Math.random() * 0.06,
      life * (0.7 + Math.random() * 0.6),
      1.5,
      { gravity: -0.25, drag: 2.6 },
    );
  }
}

/**
 * An upright oval mirror frame facing along `yaw`, `half` metres half as tall at the end of its life. A frame
 * always carries one glint that runs round it once: the single highlight of her emblem.
 */
export function ovalFrame(fx: FxKit, now: number, life: number, x: number, h: number, z: number, yaw: number, from: number, to: number, teamHex: number, cfg: FxMeshConfig = {}): void {
  fx.emit(POOL.frame, now, life, x, h, z, teamHex, LILAC, {
    sx0: from,
    sx1: to,
    ry: yaw,
    p1: 0.3,
    p2: 1.6,
    p3: LINE.whole,
    ex0: 0.3,
    ex2: 0.8,
    easePower: 3.2,
    ...cfg,
  });
}
