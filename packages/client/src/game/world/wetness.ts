import type { Field } from "./fields.ts";

/** Sample spacing of the wetness map (metres). */
export const WET_STEP = 0.25;
/** Depth into the walkable ground (metres from the curb) that the blue channel spans. */
export const WET_DEPTH = 8;
/** The water level at which a low spot holds a puddle; the shader draws the shoreline at this value. */
export const POOL_LEVEL = 0.5;
/** How far the uneven ground lies above the water on average: sets the share of the road under puddles. */
const DRAINED = 0.13;
/**
 * Water runs off the crown of a road into its gutters: the strip along a curb (from `gutter[0]` to `gutter[3]` metres
 * in, full between the middle two) lies lower by `gutterDrop`, the middle beyond `crown[0]` rises by `crownRise`.
 */
export const RUNOFF = { gutter: [0.1, 0.5, 1.1, 2.4], gutterDrop: 0.1, crown: [2.6, 5.0], crownRise: 0.05 } as const;

/**
 * Where rain water stands on the walkable ground, derived from its shape: R the water level the uneven ground alone
 * gives (the shader adds the run-off from B, which interpolates cleanly along a slanted curb, and draws a puddle
 * where the sum passes POOL_LEVEL), G how damp the asphalt is outside puddles (0 dry, 1 soaked), B the depth into
 * the walkable ground from its edge over WET_DEPTH, A unused (255).
 */
export interface WetnessMap {
  cols: number;
  rows: number;
  step: number;
  bytes: Uint8Array;
}

function hash(ix: number, iy: number, seed: number): number {
  let h = Math.imul(ix, 374761393) ^ Math.imul(iy, 668265263) ^ Math.imul(seed, 1274126177);
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967295;
}

/** Smooth value noise in 0..1 with features of `wavelength` metres. */
export function valueNoise(x: number, y: number, wavelength: number, seed: number): number {
  const fx = x / wavelength;
  const fy = y / wavelength;
  const ix = Math.floor(fx);
  const iy = Math.floor(fy);
  const tx = fx - ix;
  const ty = fy - iy;
  const sx = tx * tx * (3 - 2 * tx);
  const sy = ty * ty * (3 - 2 * ty);
  const top = hash(ix, iy, seed) * (1 - sx) + hash(ix + 1, iy, seed) * sx;
  const bottom = hash(ix, iy + 1, seed) * (1 - sx) + hash(ix + 1, iy + 1, seed) * sx;
  return top * (1 - sy) + bottom * sy;
}

const clamp01 = (v: number): number => Math.max(0, Math.min(1, v));
const ramp = (a: number, b: number, v: number): number => clamp01((v - a) / (b - a));

/** The water level the uneven ground alone gives: low spots from 0.7 to 3.6 m across. */
export function groundLevel(x: number, y: number): number {
  const ground = valueNoise(x, y, 3.6, 11) * 0.42 + valueNoise(x, y, 1.5, 23) * 0.36 + valueNoise(x, y, 0.7, 37) * 0.22;
  return clamp01(ground - DRAINED);
}

/** How much the run-off raises the water level at a depth into the walkable ground. */
export function runoff(depth: number): number {
  const g = RUNOFF.gutter;
  return ramp(g[0], g[1], depth) * (1 - ramp(g[2], g[3], depth)) * RUNOFF.gutterDrop - ramp(RUNOFF.crown[0], RUNOFF.crown[1], depth) * RUNOFF.crownRise;
}

/** The same run-off for the road shader, from the depth in metres. */
export const RUNOFF_GLSL = /* glsl */ `
  float wetRunoff(float depth) {
    float gutter = clamp((depth - ${RUNOFF.gutter[0].toFixed(2)}) / ${(RUNOFF.gutter[1] - RUNOFF.gutter[0]).toFixed(2)}, 0.0, 1.0)
      * (1.0 - clamp((depth - ${RUNOFF.gutter[2].toFixed(2)}) / ${(RUNOFF.gutter[3] - RUNOFF.gutter[2]).toFixed(2)}, 0.0, 1.0));
    float crown = clamp((depth - ${RUNOFF.crown[0].toFixed(2)}) / ${(RUNOFF.crown[1] - RUNOFF.crown[0]).toFixed(2)}, 0.0, 1.0);
    return gutter * ${RUNOFF.gutterDrop.toFixed(3)} - crown * ${RUNOFF.crownRise.toFixed(3)};
  }
`;

/** The water level of one spot of walkable ground; a puddle stands where it passes POOL_LEVEL. */
export function poolLevel(x: number, y: number, depth: number): number {
  return depth <= 0 ? 0 : clamp01(groundLevel(x, y) + runoff(depth));
}

/** Dampness outside puddles: soaked beside standing water and in the gutters, drier on the crown, with dry patches. */
export function dampness(x: number, y: number, depth: number): number {
  if (depth <= 0) return 0;
  const level = poolLevel(x, y, depth);
  const patch = valueNoise(x, y, 9.5, 51) * 0.6 + valueNoise(x, y, 3.1, 67) * 0.4;
  const dry = ramp(0.6, 0.74, patch) * (1 - ramp(0.34, 0.46, level));
  const base = 0.58 + 0.3 * (1 - ramp(1.2, 4.5, depth)) + 0.22 * ramp(0.3, POOL_LEVEL, level);
  return clamp01(base * (1 - 0.8 * dry));
}

/**
 * The wetness map of a walkable field. `deep` is the signed distance to the walkable area with a range of at least
 * WET_DEPTH (negative inside), sampled at `step`.
 */
export function wetnessMap(deep: Field, step = WET_STEP): WetnessMap {
  const { cols, rows } = deep;
  const bytes = new Uint8Array(cols * rows * 4);
  for (let j = 0; j < rows; j++) {
    const y = (j + 0.5) * step;
    for (let i = 0; i < cols; i++) {
      const x = (i + 0.5) * step;
      const depth = Math.min(WET_DEPTH, -deep.d[j * cols + i]);
      const k = (j * cols + i) * 4;
      bytes[k] = depth <= 0 ? 0 : Math.round(groundLevel(x, y) * 255);
      bytes[k + 1] = Math.round(dampness(x, y, depth) * 255);
      bytes[k + 2] = Math.round(clamp01(depth / WET_DEPTH) * 255);
      bytes[k + 3] = 255;
    }
  }
  return { cols, rows, step, bytes };
}
