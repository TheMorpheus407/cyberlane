// OMA's drawing tools: her own pooled shapes and the three calls every beat of her kit is drawn with.
import * as THREE from "three";
import type { HeroPoolSpec } from "../heroFx/heroKit.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { OMA_LINE_FRAG, OMA_MARK_FRAG, OMA_SHEET_FRAG } from "./shaders.ts";

/** Sky blue and cream (`docs/characters/oma.md`), and the brass of the cane's ferrule. */
export const OMA_SKY = 0x6fc0ff;
export const OMA_CREAM = 0xf3e6c8;
export const OMA_BRASS = 0xffcf8a;

/** Tilt that turns a flat sign toward the match camera. */
const FACE_CAMERA = Math.PI * 0.3;
/** Height of ground sheets over the road, above the build's telegraphs. */
const SHEET_Y = 0.094;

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

export const OMA_POOLS: Readonly<Record<string, HeroPoolSpec>> = {
  "oma:sheets": { geometry: sheetGeo, fragment: OMA_SHEET_FRAG, count: 14, renderOrder: 6.5, noise: false },
  "oma:lines": { geometry: lineGeo, fragment: OMA_LINE_FRAG, count: 24, renderOrder: 8.9, noise: false },
  "oma:marks": { geometry: sheetGeo, fragment: OMA_MARK_FRAG, count: 20, renderOrder: 9.05, noise: false },
};

export interface SheetOpts {
  /** Yaw of the sheet's forward axis. */
  yaw?: number;
  flag?: number;
  ex0?: number;
  ex2?: number;
  intensity?: number;
  /** Half extents when the sheet is not round (the dash tape). */
  halfWidth?: number;
  tag?: number;
}

/** A ground sheet of `radius` metres at (x, z); `mode` is one of `SHEET`. */
export function sheet(kit: FxKit, now: number, life: number, x: number, z: number, radius: number, teamHex: number, mode: number, o: SheetOpts = {}): void {
  kit.emit("oma:sheets", now, life, x, SHEET_Y, z, teamHex, OMA_SKY, {
    sx0: o.halfWidth ?? radius,
    sy0: 1,
    sz0: radius,
    ry: o.yaw ?? 0,
    p1: mode,
    p2: o.intensity ?? 1.1,
    p3: o.flag ?? 0,
    ex0: o.ex0 ?? 0,
    ex1: radius,
    ex2: o.ex2 ?? o.halfWidth ?? 0,
    tag: o.tag ?? 0,
  });
}

/** A drafting line from (x0, z0) to (x1, z1) at height `h`, `width` metres across; `mode` is one of `LINE`. */
export function line(kit: FxKit, now: number, life: number, x0: number, z0: number, x1: number, z1: number, h: number, width: number, teamHex: number, mode: number, intensity = 1.15): void {
  const dx = x1 - x0;
  const dz = z1 - z0;
  const length = Math.hypot(dx, dz);
  if (length < 0.05) return;
  kit.emit("oma:lines", now, life, x0, h, z0, teamHex, OMA_SKY, {
    sx0: width,
    sy0: 1,
    sz0: length,
    ry: Math.atan2(dx, dz),
    p1: mode,
    p2: intensity,
    ex0: width,
    ex1: length,
  });
}

/** An upright sign of `size` metres (half extent) at (x, h, z), facing the camera; `mode` is one of `MARK`. */
export function mark(kit: FxKit, now: number, life: number, x: number, h: number, z: number, size: number, teamHex: number, mode: number, intensity = 1.2): void {
  kit.emit("oma:marks", now, life, x, h, z, teamHex, OMA_SKY, { sx0: size, sy0: 1, sz0: size, rx: FACE_CAMERA, p1: mode, p2: intensity, ex1: size });
}

/** A sign that is redrawn every frame under `tag` and so does not animate by its age; `level` feeds the spirit level. */
export function heldMark(kit: FxKit, now: number, x: number, h: number, z: number, size: number, teamHex: number, mode: number, tag: number, level = 0, intensity = 1.1): void {
  kit.emit("oma:marks", now, 0.09, x, h, z, teamHex, OMA_SKY, { sx0: size, sy0: 1, sz0: size, rx: FACE_CAMERA, p1: mode, p2: intensity, p3: 1, ex0: level, ex1: size, tag });
}

/** A drafting line that stands on the ground at (x, z) and runs `height` metres up from `h`. */
export function standingLine(kit: FxKit, now: number, life: number, x: number, z: number, h: number, height: number, width: number, teamHex: number, mode: number, intensity = 1.2): void {
  kit.emit("oma:lines", now, life, x, h, z, teamHex, OMA_SKY, { sx0: width, sy0: 1, sz0: height, rx: -Math.PI / 2, p1: mode, p2: intensity, ex0: width, ex1: height });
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
