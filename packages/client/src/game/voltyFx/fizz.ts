// VOLTY's drawing tools: his own pooled shapes and the few calls every beat of his kit is drawn with.
import * as THREE from "three";
import type { HeroPoolSpec } from "../heroFx/heroKit.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { VOLTY_BOLT_FRAG, VOLTY_MARK_FRAG, VOLTY_SHEET_FRAG } from "./shaders.ts";

/**
 * His second colour in effects and effect lights: Higgsfield's lime thinned almost to white. The full lime is a
 * team's colour, so in a fight it stays on his suit; the white is that of his head and mittens
 * (`docs/characters/volty.md`).
 */
export const VOLTY_SPARK = 0xecffa8;
export const VOLTY_WHITE = 0xf6fbff;

/** Tilt that turns a flat sign toward the match camera. */
const FACE_CAMERA = Math.PI * 0.3;
/** Height of ground sheets over the road, above the build's telegraphs. */
const SHEET_Y = 0.096;

function sheetGeo(): THREE.BufferGeometry {
  const geo = new THREE.PlaneGeometry(2, 2);
  geo.rotateX(-Math.PI / 2);
  // After the turn the plane's V runs toward -Z; the shaders read V as forward (+Z).
  const uv = geo.getAttribute("uv");
  for (let i = 0; i < uv.count; i++) uv.setY(i, 1 - uv.getY(i));
  return geo;
}

function lineGeo(): THREE.BufferGeometry {
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.Float32BufferAttribute([-0.5, 0, 0, 0.5, 0, 0, -0.5, 0, 1, 0.5, 0, 1], 3));
  geo.setAttribute("normal", new THREE.Float32BufferAttribute([0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0], 3));
  geo.setAttribute("uv", new THREE.Float32BufferAttribute([0, 0, 1, 0, 0, 1, 1, 1], 2));
  geo.setIndex([0, 2, 1, 1, 2, 3]);
  return geo;
}

export const VOLTY_POOLS: Readonly<Record<string, HeroPoolSpec>> = {
  "volty:sheets": { geometry: sheetGeo, fragment: VOLTY_SHEET_FRAG, count: 14, renderOrder: 6.5, noise: false },
  "volty:bolts": { geometry: lineGeo, fragment: VOLTY_BOLT_FRAG, count: 22, renderOrder: 8.9, noise: false },
  "volty:marks": { geometry: sheetGeo, fragment: VOLTY_MARK_FRAG, count: 26, renderOrder: 9.05, noise: false },
};

export interface SheetOpts {
  /** Yaw of the sheet's forward axis. */
  yaw?: number;
  flag?: number;
  ex0?: number;
  ex2?: number;
  intensity?: number;
  /** Half width when the sheet is not round (the lane). */
  halfWidth?: number;
  tag?: number;
}

/** A ground sheet of `radius` metres at (x, z); `mode` is one of `SHEET`. */
export function sheet(kit: FxKit, now: number, life: number, x: number, z: number, radius: number, teamHex: number, mode: number, o: SheetOpts = {}): void {
  kit.emit("volty:sheets", now, life, x, SHEET_Y, z, teamHex, VOLTY_SPARK, {
    sx0: o.halfWidth ?? radius,
    sy0: 1,
    sz0: radius,
    ry: o.yaw ?? 0,
    p1: mode,
    p2: o.intensity ?? 1.15,
    p3: o.flag ?? 0,
    ex0: o.ex0 ?? 0,
    ex1: radius,
    ex2: o.ex2 ?? o.halfWidth ?? 0,
    tag: o.tag ?? 0,
  });
}

/** A line from (x0, z0) to (x1, z1) at height `h`, `width` metres across, lying flat; `mode` is one of `BOLT`. */
export function bolt(kit: FxKit, now: number, life: number, x0: number, z0: number, x1: number, z1: number, h: number, width: number, teamHex: number, mode: number, travels = false, intensity = 1.25): void {
  const dx = x1 - x0;
  const dz = z1 - z0;
  const length = Math.hypot(dx, dz);
  if (length < 0.05) return;
  kit.emit("volty:bolts", now, life, x0, h, z0, teamHex, VOLTY_SPARK, {
    sx0: width,
    sy0: 1,
    sz0: length,
    ry: Math.atan2(dx, dz),
    p1: mode,
    p2: intensity,
    p3: travels ? 1 : 0,
    ex0: width,
    ex1: length,
  });
}

/** A line that stands at (x, z) and runs `height` metres up from `h` (a strike from above, a rocket's jet). */
export function standingBolt(kit: FxKit, now: number, life: number, x: number, z: number, h: number, height: number, width: number, teamHex: number, mode: number, travels = false): void {
  kit.emit("volty:bolts", now, life, x, h, z, teamHex, VOLTY_SPARK, { sx0: width, sy0: 1, sz0: height, rx: -Math.PI / 2, p1: mode, p2: 1.3, p3: travels ? 1 : 0, ex0: width, ex1: height });
}

export interface MarkOpts {
  /** Velocity in metres per second (x, up, z). */
  vx?: number;
  vy?: number;
  vz?: number;
  /** Size at the end of its life, as a factor. */
  grow?: number;
  seed?: number;
  intensity?: number;
}

/** An upright sign of `size` metres (half extent) at (x, h, z), facing the camera; `mode` is one of `MARK`. */
export function mark(kit: FxKit, now: number, life: number, x: number, h: number, z: number, size: number, teamHex: number, mode: number, o: MarkOpts = {}): void {
  const end = size * (o.grow ?? 1);
  kit.emit("volty:marks", now, life, x, h, z, teamHex, VOLTY_SPARK, {
    sx0: size,
    sy0: 1,
    sz0: size,
    sx1: end,
    sz1: end,
    rx: FACE_CAMERA,
    vx: o.vx ?? 0,
    vy: o.vy ?? 0,
    vz: o.vz ?? 0,
    p1: mode,
    p2: o.intensity ?? 1.2,
    ex0: o.seed ?? 0,
  });
}

/** A sign that is redrawn every frame under `tag` and so does not animate by its age. */
export function heldMark(kit: FxKit, now: number, x: number, h: number, z: number, size: number, teamHex: number, mode: number, tag: number, intensity = 1.1): void {
  kit.emit("volty:marks", now, 0.09, x, h, z, teamHex, VOLTY_SPARK, { sx0: size, sy0: 1, sz0: size, rx: FACE_CAMERA, p1: mode, p2: intensity, p3: 1, tag });
}

/** Loose fizz: round sparks that float up and drift, in his pale lime, the team colour and white. */
export function fizz(kit: FxKit, now: number, x: number, h: number, z: number, spread: number, count: number, teamHex: number, rise = 1.6): void {
  for (let i = 0; i < kit.scaledCount(count); i++) {
    const a = Math.random() * Math.PI * 2;
    const rr = Math.sqrt(Math.random()) * spread;
    kit.sparks.emit(
      now,
      SparkKind.Ember,
      x + Math.cos(a) * rr,
      h + (Math.random() - 0.3) * 0.3,
      z + Math.sin(a) * rr,
      Math.cos(a) * 0.5,
      rise * (0.5 + Math.random()),
      Math.sin(a) * 0.5,
      i % 3 === 0 ? teamHex : i % 3 === 1 ? VOLTY_SPARK : VOLTY_WHITE,
      0.07 + Math.random() * 0.08,
      0.45 + Math.random() * 0.45,
      1.9,
      { gravity: -1.1, drag: 1.4 },
    );
  }
}

/** Jagged sparks thrown along a direction: what a bolt leaves where it lands. */
export function zap(kit: FxKit, now: number, x: number, h: number, z: number, ux: number, uy: number, count: number, teamHex: number, speed = 8.5): void {
  kit.sparks.burst(now, x, h, z, teamHex, VOLTY_SPARK, kit.scaledCount(count), speed, { x: ux, y: 0.3, z: uy, coneSpread: 0.9 }, 1.3, 1.8);
}

export interface Aim {
  ux: number;
  uy: number;
  /** Unit vector to the right of the aim. */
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
