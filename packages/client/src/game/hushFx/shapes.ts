// The handful of shapes HUSH's abilities are composed of, as calls on the effect layer: a slab, a standing frame
// that reads from every side, a row of five flames, chips of stone, dust, candle embers and candle light.
import type { FxKit } from "../sudoFx/fxKit.ts";
import type { FxMeshConfig } from "../sudoFx/fxKit.ts";
import type { FlameOrder, GroundPoint } from "./layout.ts";
import { flameTurn } from "./layout.ts";
import { FLAME, HUSH_BONE, HUSH_CANDLE, SLAB } from "./palette.ts";

/** Seconds a shape born with `ex3` set flashes in candle light, whatever its life. */
const FLASH_SECONDS = 0.07;

/** `ex3` for a shape of the given life that flashes at birth (`strength` stretches the flash). */
export function flashShare(life: number, strength = 1): number {
  return Math.min(0.6, (FLASH_SECONDS * strength) / Math.max(life, 0.04));
}

/** Flames lean back a little toward the camera above the lane, so they are seen whole. */
const FLAME_LEAN = -0.38;

/** A box standing on `base`: `w` across, `hgt` high, `depth` along the yaw's direction. `cfg.ex3` 1 makes it flash at birth. */
export function slab(fx: FxKit, now: number, life: number, x: number, base: number, z: number, w: number, hgt: number, depth: number, yaw: number, teamHex: number, cfg: FxMeshConfig = {}): void {
  fx.emit("hushSlabs", now, life, x, base, z, teamHex, HUSH_BONE, { sx0: w, sy0: hgt, sz0: depth, ry: yaw, p1: SLAB.monolith, p2: 1.1, ...cfg, ex3: cfg.ex3 ? flashShare(life, cfg.ex3) : 0 });
}

/**
 * Two upright quads crossed on one axis, one across the yaw's direction and one along it. A single flat frame
 * turns edge-on to the camera for half of all aims; the pair shows a full rectangle from every side. It ends
 * `grow` times its size.
 */
export function standing(fx: FxKit, now: number, life: number, x: number, base: number, z: number, w: number, hgt: number, yaw: number, teamHex: number, grow: number, cfg: FxMeshConfig): void {
  for (const turn of [0, Math.PI / 2]) {
    fx.emit("hushPanels", now, life, x, base, z, teamHex, HUSH_BONE, { p2: 1.15, ...cfg, ex3: cfg.ex3 ? flashShare(life, cfg.ex3) : 0, sx0: w, sy0: hgt, sz0: 1, sx1: w * grow, sy1: hgt * grow, sz1: 1, ry: yaw + turn });
  }
}

export interface FlameRowLook {
  height: number;
  /** Height of the flames' feet above the road. */
  base: number;
  life: number;
  /** Share of the life over which the row lights, and its order; `lightOver` 0 lights all at birth. */
  lightOver?: number;
  lightOrder?: FlameOrder;
  /** Share of the life at which the first flame goes out, the span over which the rest follow, and their order. */
  outFrom?: number;
  outOver?: number;
  outOrder?: FlameOrder;
  boxed?: boolean;
  intensity?: number;
}

/** A row of five flames on the given points; each lights and goes out at its turn. */
export function flames(fx: FxKit, now: number, points: readonly GroundPoint[], teamHex: number, look: FlameRowLook): void {
  points.forEach((pt, i) => {
    const litAt = (look.lightOver ?? 0) * flameTurn(i, look.lightOrder ?? "inOrder");
    const outAt = look.outFrom === undefined ? 0 : look.outFrom + (look.outOver ?? 0) * flameTurn(i, look.outOrder ?? "inOrder");
    fx.emit("hushFlames", now, look.life, pt.x, look.base, pt.z, teamHex, HUSH_CANDLE, {
      sx0: look.height * 0.72,
      sy0: look.height,
      sz0: 1,
      rx: FLAME_LEAN,
      p1: look.boxed ? FLAME.boxed : FLAME.bare,
      p2: look.intensity ?? 1.25,
      ex0: i * 0.37 + pt.x * 0.13,
      ex1: litAt,
      ex2: outAt,
    });
  });
}

/** One flame held from frame to frame (tagged), lit or standing as an outline. */
export function heldFlame(fx: FxKit, now: number, tag: number, x: number, base: number, z: number, height: number, lit: boolean, teamHex: number, boxed = false): void {
  fx.emit("hushFlames", now, 0.09, x, base, z, teamHex, HUSH_CANDLE, {
    sx0: height * 0.72,
    sy0: height,
    sz0: 1,
    rx: FLAME_LEAN,
    p1: boxed ? FLAME.boxed : FLAME.bare,
    p2: 1.25,
    p3: 1,
    ex0: tag * 0.37,
    ex1: lit ? 0 : 2,
    tag,
  });
}

/** Square chips of stone thrown along (`dx`, `dz`); they tumble, shrink and are gone. Nothing pointed flies off HUSH. */
export function chips(fx: FxKit, now: number, x: number, y: number, z: number, dx: number, dz: number, count: number, teamHex: number, speed = 4.2, spread = 0.9): void {
  for (let i = 0; i < fx.scaledCount(count); i++) {
    const s = speed * (0.4 + Math.random() * 0.8);
    const size = 0.09 + Math.random() * 0.12;
    const life = 0.34 + Math.random() * 0.3;
    fx.emit("hushChips", now, life, x + (Math.random() - 0.5) * 0.3, y + (Math.random() - 0.5) * 0.4, z + (Math.random() - 0.5) * 0.3, teamHex, HUSH_BONE, {
      vx: (dx + (Math.random() - 0.5) * spread) * s,
      vy: 0.4 + Math.random() * 2.2,
      vz: (dz + (Math.random() - 0.5) * spread) * s,
      sx0: size,
      sy0: size,
      sz0: 1,
      sx1: size * 0.25,
      sy1: size * 0.25,
      rz: Math.random() * Math.PI,
      vrz: (Math.random() - 0.5) * 8,
      p1: i % 3 === 0 ? SLAB.frame : SLAB.monolith,
      p2: 1.2,
      ex3: flashShare(life),
      easePower: 1.4,
    });
  }
}

/** Pale dust: bone-white squares that roll out low over the road and settle. */
export function dust(fx: FxKit, now: number, x: number, z: number, radius: number, count: number): void {
  for (let i = 0; i < fx.scaledCount(count); i++) {
    const a = Math.random() * Math.PI * 2;
    const r = radius * (0.3 + Math.random() * 0.7);
    const size = 0.1 + Math.random() * 0.12;
    fx.emit("hushChips", now, 0.45 + Math.random() * 0.35, x + Math.cos(a) * r * 0.5, 0.1 + Math.random() * 0.2, z + Math.sin(a) * r * 0.5, HUSH_BONE, HUSH_BONE, {
      vx: Math.cos(a) * 1.6,
      vy: 0.15 + Math.random() * 0.3,
      vz: Math.sin(a) * 1.6,
      sx0: size,
      sy0: size,
      sz0: 1,
      sx1: size * 1.6,
      sy1: size * 0.3,
      p1: SLAB.frame,
      p2: 0.7,
      easePower: 1.6,
    });
  }
}

/** Candle sparks: small lit squares that rise slowly and linger after a beat, glowing for most of their life. */
export function embers(fx: FxKit, now: number, x: number, z: number, radius: number, count: number, teamHex: number, life = 1.2, baseY = 0.3): void {
  for (let i = 0; i < fx.scaledCount(count); i++) {
    const a = Math.random() * Math.PI * 2;
    const r = Math.sqrt(Math.random()) * radius;
    const size = 0.05 + Math.random() * 0.05;
    fx.emit("hushChips", now, life * (0.7 + Math.random() * 0.5), x + Math.cos(a) * r, baseY + Math.random() * 0.5, z + Math.sin(a) * r, teamHex, HUSH_CANDLE, {
      vx: (Math.random() - 0.5) * 0.3,
      vy: 0.45 + Math.random() * 0.7,
      vz: (Math.random() - 0.5) * 0.3,
      sx0: size,
      sy0: size,
      sz0: 1,
      sx1: size * 0.4,
      sy1: size * 0.4,
      rz: Math.random() * Math.PI,
      vrz: (Math.random() - 0.5) * 2,
      p1: SLAB.monolith,
      p2: 1.5,
      ex3: 0.9,
      easePower: 1.2,
    });
  }
}

/** The flash of an impact: a square of candle-white light for four frames, and its light on the road and on bodies. */
export function impactFlash(fx: FxKit, now: number, x: number, y: number, z: number, size: number): void {
  fx.emit("hushChips", now, 0.07, x, y, z, HUSH_CANDLE, HUSH_CANDLE, { sx0: size * 0.6, sy0: size * 0.6, sz0: 1, sx1: size * 1.5, sy1: size * 1.5, p1: SLAB.monolith, p2: 2.2, ex3: 0.6, easePower: 2 });
  fx.lights.burst(now, x, y, z, HUSH_CANDLE, 2.2 + size, 2.4, 0.12, 0.008, 5);
}

/** Warm candle light on the road and on the figures near it. */
export function candleLight(fx: FxKit, now: number, x: number, y: number, z: number, radius: number, peak: number, life: number, attack = 0.02, priority = 3): void {
  fx.lights.burst(now, x, y, z, HUSH_CANDLE, radius, peak, life, attack, priority);
}
