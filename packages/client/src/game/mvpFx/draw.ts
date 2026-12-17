// MVP's four shapes as calls: a gear, an emblem, a strip, a ring. Every effect of her kit is composed of these
// (and the shared sparks and lights), so the choreography files read as what is shown, not as shader parameters.
import type { FxKit } from "../sudoFx/fxKit.ts";
import { MVP_BRASS } from "./palette.ts";
import type { GEAR, RACK, RING, SEAL } from "./shaders.ts";

export const MVP_POOL = { gears: "mvp:gears", seals: "mvp:seals", racks: "mvp:racks", rings: "mvp:rings" } as const;

/** Tilt that turns a flat plate to face the match camera. */
export const FACE_CAMERA = 0.66;

interface Common {
  /** Brightness; 1 is plain enamel, the ivory edge blooms from about 1.3. */
  hdr?: number;
  /** A shape with a tag is one object that is moved by emitting it again. */
  tag?: number;
  yaw?: number;
  tilt?: number;
  vx?: number;
  vy?: number;
  vz?: number;
  ease?: number;
  phase?: number;
}

export interface GearCall extends Common {
  style: (typeof GEAR)[keyof typeof GEAR];
  size: number;
  /** Size at the end of its life; the same when left out. */
  size1?: number;
  teeth: number;
  /** Teeth per second, signed. */
  speed?: number;
  ratchet?: boolean;
}

export function gear(fx: FxKit, now: number, life: number, x: number, h: number, z: number, teamHex: number, c: GearCall): void {
  fx.emit(MVP_POOL.gears, now, life, x, h, z, teamHex, MVP_BRASS, {
    sx0: c.size,
    sz0: c.size,
    sx1: c.size1 ?? c.size,
    sz1: c.size1 ?? c.size,
    rx: c.tilt ?? 0,
    ry: c.yaw ?? 0,
    vx: c.vx,
    vy: c.vy,
    vz: c.vz,
    p1: c.phase ?? 0,
    p2: c.hdr ?? 1.1,
    ex0: c.teeth,
    ex1: c.style,
    ex2: c.speed ?? 0,
    ex3: c.ratchet ? 1 : 0,
    easePower: c.ease ?? 2.6,
    tag: c.tag,
  });
}

export interface SealCall extends Common {
  style: (typeof SEAL)[keyof typeof SEAL];
  size: number;
  size1?: number;
  /** Coils of the spring; for the dial the share of its life in which the hand completes its sweep. */
  count?: number;
  /** Radians per second for the spring and the disc, clicks per second for the key, the hand's whole sweep for the dial. */
  speed?: number;
  /** On the road: gives way inside team rings too. */
  ground?: boolean;
}

export function seal(fx: FxKit, now: number, life: number, x: number, h: number, z: number, teamHex: number, c: SealCall): void {
  fx.emit(MVP_POOL.seals, now, life, x, h, z, teamHex, MVP_BRASS, {
    sx0: c.size,
    sz0: c.size,
    sx1: c.size1 ?? c.size,
    sz1: c.size1 ?? c.size,
    rx: c.tilt ?? 0,
    ry: c.yaw ?? 0,
    vx: c.vx,
    vy: c.vy,
    vz: c.vz,
    p1: c.phase ?? 0,
    p2: c.hdr ?? 1.0,
    ex0: c.count ?? 0,
    ex1: c.style,
    ex2: c.speed ?? 0,
    ex3: c.ground ? 1 : 0,
    easePower: c.ease ?? 2.6,
    tag: c.tag,
  });
}

export interface RackCall extends Common {
  style: (typeof RACK)[keyof typeof RACK];
  length: number;
  length1?: number;
  width: number;
  count?: number;
  /** Plates only: navy enamel with a brass rim. */
  navy?: boolean;
  /** Radians per second about the vertical: a plate that swings. */
  swing?: number;
}

/** A strip that starts at the given point and runs along `yaw`. */
export function rack(fx: FxKit, now: number, life: number, x: number, h: number, z: number, teamHex: number, c: RackCall): void {
  fx.emit(MVP_POOL.racks, now, life, x, h, z, teamHex, MVP_BRASS, {
    sx0: c.width,
    sy0: 1,
    sz0: c.length,
    sx1: c.width,
    sz1: c.length1 ?? c.length,
    rx: c.tilt ?? 0,
    ry: c.yaw ?? 0,
    vry: c.swing,
    vx: c.vx,
    vy: c.vy,
    vz: c.vz,
    p1: c.phase ?? 0,
    p2: c.hdr ?? 1.1,
    ex0: c.count ?? 1,
    ex1: c.style,
    ex2: c.navy ? 1 : 0,
    easePower: c.ease ?? 2.6,
    tag: c.tag,
  });
}

export interface RingCall extends Common {
  style: (typeof RING)[keyof typeof RING];
  radius: number;
  radius1?: number;
  count: number;
  /** Share of the circle that is drawn, centred on `yaw`; 1 is the whole circle. */
  share?: number;
  wipe?: "around" | "open";
  /** Radians per second about the vertical. */
  spin?: number;
}

export function ring(fx: FxKit, now: number, life: number, x: number, h: number, z: number, teamHex: number, c: RingCall): void {
  fx.emit(MVP_POOL.rings, now, life, x, h, z, teamHex, MVP_BRASS, {
    sx0: c.radius,
    sy0: 1,
    sz0: c.radius,
    sx1: c.radius1 ?? c.radius,
    sz1: c.radius1 ?? c.radius,
    rx: c.tilt ?? 0,
    ry: c.yaw ?? 0,
    vry: c.spin,
    vy: c.vy,
    p1: c.phase ?? 0,
    p2: c.hdr ?? 1.1,
    ex0: c.share ?? 1,
    ex1: c.style,
    ex2: c.count,
    ex3: c.wipe === "around" ? 1 : c.wipe === "open" ? 2 : 0,
    easePower: c.ease ?? 2.6,
    tag: c.tag,
  });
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
