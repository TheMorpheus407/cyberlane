// The building blocks MAGPIE's effects are put together from: a saw-toothed swing behind DOLORES, a gear flash,
// a mark on the road, welding sparks that fall, paint chips that fly.
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { POOL, RUST, SCRAP, SPARK_YELLOW, VERDIGRIS, WELD_WHITE } from "./palette.ts";

export interface Aim {
  ux: number;
  uy: number;
  /** Unit vector to her right, the side DOLORES is on. */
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

/** A different patch and chip pattern for every mesh, so two swings never look stamped. */
export function seed(): number {
  return Math.floor(Math.random() * 97);
}

/** Height above the road at which her ground marks lie (over the road's film, under every figure). */
export const ROAD = 0.095;

export interface Swing {
  /** Heading of the swing's middle (a mesh's +Z). */
  yaw: number;
  /** Turns the arc within its own plane once that plane stands up (0 for a flat swing). */
  pitch: number;
  /** How far the arc's plane is stood up about the heading: 0 flat, pi/2 upright with her right side up. */
  roll: number;
  /** -1 mirrors the sweep (the wipe runs the other way). */
  dir: 1 | -1;
  radius: number;
  /** Radians the arc keeps turning while it stands. */
  carry: number;
  hdr?: number;
}

/**
 * The saw-toothed trail of one swing of DOLORES: wipes in along the sweep and crumbles away.
 * With `roll` = pi/2 and `pitch` = -pi/2 the arc stands over her (an overhand heave); with `roll` = 0 it lies flat.
 */
export function swing(fx: FxKit, now: number, life: number, x: number, h: number, z: number, teamHex: number, s: Swing): void {
  fx.emit(POOL.saw, now, life, x, h, z, teamHex, RUST, {
    sx0: s.dir * s.radius * 0.94,
    sy0: s.radius,
    sz0: s.radius * 0.94,
    sx1: s.dir * s.radius * 1.04,
    sz1: s.radius * 1.04,
    ry: s.yaw,
    rx: s.pitch,
    rz: s.roll,
    // A flat arc keeps turning about the vertical, a standing one within its plane.
    vry: Math.abs(s.roll) < 0.6 ? (s.dir * s.carry) / life : 0,
    vrx: Math.abs(s.roll) < 0.6 ? 0 : (-s.dir * s.carry) / life,
    p1: seed(),
    p2: s.hdr ?? 1.3,
    p3: SCRAP.swing,
    easePower: 3,
  });
}

/** A gear that flashes up and grows: the clank of a joint, a hit, a landing. `pitch` 0 lies it on the road. */
export function gearFlash(fx: FxKit, now: number, life: number, x: number, h: number, z: number, teamHex: number, r0: number, r1: number, yaw = 0, pitch = 0, spin = 3): void {
  fx.emit(POOL.gear, now, life, x, h, z, teamHex, RUST, {
    sx0: r0,
    sy0: r0,
    sz0: r0,
    sx1: r1,
    sy1: r1,
    sz1: r1,
    ry: yaw,
    rx: pitch,
    // Only a gear lying flat can turn in its own plane with these rotations; a standing one just grows.
    vry: pitch === 0 ? spin : 0,
    p1: seed(),
    p2: 1.35,
    p3: SCRAP.ring,
    easePower: 3.2,
  });
}

/** A mark on the road in one of the `GROUND` modes; `half` are the plane's half extents across and along. */
export function mark(fx: FxKit, now: number, life: number, x: number, z: number, teamHex: number, mode: number, halfX: number, halfZ: number, yaw = 0, ex0 = 0, ex1 = 0, ex2 = 0, tag = 0): void {
  fx.emit(POOL.ground, now, life, x, ROAD, z, teamHex, RUST, {
    sx0: halfX,
    sy0: 1,
    sz0: halfZ,
    ry: yaw,
    p1: mode,
    p2: 1.15,
    p3: seed(),
    ex0,
    ex1,
    ex2,
    ex3: Math.max(halfX, halfZ),
    tag,
  });
}

/** Welding sparks: white-yellow streaks thrown along a direction that fall fast and die on the way down. */
export function weldSparks(fx: FxKit, now: number, x: number, h: number, z: number, dx: number, dh: number, dz: number, count: number, speed: number, spread = 0.7): void {
  for (let i = 0; i < fx.scaledCount(count); i++) {
    const vx = dx + (Math.random() - 0.5) * 2 * spread;
    const vh = dh + (Math.random() - 0.2) * 1.4 * spread;
    const vz = dz + (Math.random() - 0.5) * 2 * spread;
    const l = Math.hypot(vx, vh, vz) || 1;
    const v = speed * (0.45 + Math.random() * 0.8);
    fx.sparks.emit(now, SparkKind.Streak, x, h, z, (vx / l) * v, (vh / l) * v, (vz / l) * v, i % 4 === 0 ? WELD_WHITE : i % 3 === 0 ? RUST : SPARK_YELLOW, 0.05 + Math.random() * 0.05, 0.3 + Math.random() * 0.35, 2.3, {
      gravity: 15,
      drag: 1.4,
      stretch: 4 + Math.random() * 3,
    });
  }
}

/** Chips of paint and rust: tumbling squares in her two colours and the team's. */
export function chips(fx: FxKit, now: number, x: number, h: number, z: number, dx: number, dh: number, dz: number, count: number, speed: number, teamHex: number, spread = 0.9): void {
  for (let i = 0; i < fx.scaledCount(count); i++) {
    const vx = dx + (Math.random() - 0.5) * 2 * spread;
    const vh = dh + Math.random() * spread;
    const vz = dz + (Math.random() - 0.5) * 2 * spread;
    const l = Math.hypot(vx, vh, vz) || 1;
    const v = speed * (0.4 + Math.random() * 0.8);
    fx.sparks.emit(now, SparkKind.Diamond, x, h, z, (vx / l) * v, (vh / l) * v, (vz / l) * v, i % 3 === 0 ? teamHex : i % 3 === 1 ? RUST : VERDIGRIS, 0.1 + Math.random() * 0.09, 0.4 + Math.random() * 0.3, 1.5, {
      gravity: 11,
      drag: 1.6,
    });
  }
}

/** The glare of the arc itself: one small white star and a short rust light on the road and on figures. */
export function weldGlare(fx: FxKit, now: number, x: number, h: number, z: number, size: number, life = 0.12): void {
  fx.sparks.starFlare(now, x, h, z, WELD_WHITE, size, life, 2.4);
  fx.lights.burst(now, x, h, z, RUST, 2.2 + size, 1.2 + size * 0.6, life + 0.2, 0.012, 3);
}
