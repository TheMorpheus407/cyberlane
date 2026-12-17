// AFK's basic attack (`docs/characters/afk.md`, "In the match"): the emitter arm fires a keycap data packet along a
// dotted line, four corner brackets close on the target and a key is pressed where it lands. Up close the arm
// swats straight down (first hit) or the tablet slaps flat (second hit); he leans back out of his own way.
import { pushPeakingIn } from "../sudoFx/bodyMotion.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { CORE_WHITE } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { AFK_BRICK, AFK_KEY_WHITE, aimOf, FACE_CAMERA_RX, KEYCAPS, lineBetween, PIXELS, PixelMode, PlateMode, PLATES, RailMode, RAILS } from "./palette.ts";

/** Where the swat lands in front of him, metres. */
const SWAT_REACH = 1.05;
/** Height of the emitter when the shot was fired; the line to the target starts there. */
const MUZZLE_HEIGHT = 1.86;

/** Key chips knocked loose at a point: small squares that fall. */
export function keyChips(fx: FxKit, now: number, x: number, h: number, z: number, ux: number, uy: number, count: number, speed: number, teamHex: number): void {
  for (let i = 0; i < fx.scaledCount(count); i++) {
    const side = (Math.random() - 0.5) * 1.5;
    const v = speed * (0.45 + Math.random() * 0.75);
    fx.sparks.emit(
      now,
      SparkKind.Diamond,
      x,
      h + (Math.random() - 0.3) * 0.3,
      z,
      (ux + uy * side) * v,
      1.2 + Math.random() * 2.6,
      (uy - ux * side) * v,
      i % 3 === 0 ? AFK_KEY_WHITE : i % 3 === 1 ? AFK_BRICK : teamHex,
      0.07 + Math.random() * 0.07,
      0.34 + Math.random() * 0.26,
      1.6,
      { gravity: 9.5, drag: 1.2, vRot: (Math.random() - 0.5) * 14 },
    );
  }
}

/** A square frame tightens on the lens while the arm comes forward. */
export function basicPrep(fx: FxKit, now: number, unitId: number, mx: number, mh: number, my: number, teamHex: number, progress: number): void {
  const p = Math.max(0, Math.min(1, progress));
  const half = 0.34 - 0.16 * p;
  fx.emit(PLATES, now, 0.09, mx, mh, my, teamHex, AFK_BRICK, { sx0: half, sz0: half, rx: FACE_CAMERA_RX, p1: PlateMode.SquareRing, p2: 1.2 + 0.6 * p, ex0: 3, tag: 1000 + unitId });
  fx.lights.hold(now, 1000 + unitId, mx, mh, my, teamHex, 2.0, 0.6 * p, 0.08, 1);
}

/** The shot leaves: a square muzzle flash across the barrel, a short line ahead of it, a spent key thrown clear. */
export function basicRangedRelease(fx: FxKit, now: number, unitId: number, ox: number, oy: number, mx: number, mh: number, my: number, dx: number, dy: number, teamHex: number, comboStep: number): void {
  const { ux, uy, nx, ny, yaw } = aimOf(dx, dy);
  const finisher = comboStep % 3 === 2;
  const size = finisher ? 1.35 : 1;
  // The arm takes the recoil; his body only gives a little.
  fx.motion.push(unitId, now, { dirX: -ux, dirZ: -uy, slide: finisher ? 0.08 : 0.04, tilt: finisher ? 0.07 : 0.035, life: 0.2 });
  fx.kick(unitId, -ux, -uy, finisher ? 5 : 3, 90);
  for (const [half0, half1, life] of [
    [0.1, 0.4, 0.13],
    [0.06, 0.24, 0.18],
  ] as const) {
    fx.emit(PLATES, now, life, mx + ux * 0.08, mh, my + uy * 0.08, teamHex, AFK_BRICK, {
      sx0: half0 * size,
      sz0: half0 * size,
      sx1: half1 * size,
      sz1: half1 * size,
      rx: Math.PI / 2,
      ry: yaw,
      p1: PlateMode.SquareRing,
      p2: 2.0,
      ex0: 3,
      ex3: 1,
      easePower: 3,
    });
  }
  fx.emit(RAILS, now, 0.12, mx, mh, my, teamHex, AFK_BRICK, {
    sx0: 0.11 * size,
    sy0: 0.11 * size,
    sz0: 1.9 * size,
    ry: yaw,
    rx: 0.1,
    p1: RailMode.Dotted,
    p2: 1.7,
    ex0: 1.9 * size,
    ex1: 0.3,
    ex2: 30,
  });
  fx.sparks.starFlare(now, mx + ux * 0.1, mh, my + uy * 0.1, CORE_WHITE, finisher ? 0.6 : 0.42, 0.1, 2.0);
  // the spent key flips out to his right
  fx.sparks.emit(now, SparkKind.Diamond, mx - ux * 0.2, mh, my - uy * 0.2, nx * 2.2 - ux * 0.6, 2.6, ny * 2.2 - uy * 0.6, AFK_KEY_WHITE, 0.11, 0.55, 1.5, { gravity: 10, drag: 0.6, vRot: 16 });
  fx.lights.burst(now, mx + ux * 0.3, mh, my + uy * 0.3, teamHex, 2.4, finisher ? 1.7 : 1.3, 0.16, 0.01, 3);
  fx.lights.burst(now, ox + ux * 0.9, 0.5, oy + uy * 0.9, AFK_BRICK, 1.8, 0.8, 0.22, 0.01, 2);
}

/** Wind-up of the swat: he leans back while the arm rears up, furthest back on the hit. */
export function basicMeleeWindup(fx: FxKit, now: number, unitId: number, dx: number, dy: number, releaseIn: number): void {
  const { ux, uy } = aimOf(dx, dy);
  fx.motion.push(unitId, now, pushPeakingIn(releaseIn, 0.3, { dirX: -ux, dirZ: -uy, slide: 0.07, tilt: 0.1 }));
}

/** The swat lands in front of him: a line straight down (or the tablet's flat panel), a square shock on the road. */
export function basicMeleeRelease(fx: FxKit, now: number, unitId: number, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number, stepped: boolean): void {
  const { ux, uy, nx, ny, yaw } = aimOf(dx, dy);
  const tablet = comboStep % 2 === 1;
  // the emitter arm stands on his right, the screen arm on his left
  const side = tablet ? -1 : 1;
  const ix = ox + ux * SWAT_REACH + nx * 0.16 * side;
  const iz = oy + uy * SWAT_REACH + ny * 0.16 * side;
  if (!stepped) fx.motion.push(unitId, now, { dirX: -ux, dirZ: -uy, slide: 0.05, tilt: 0.07, life: 0.26, attack: 0.2 });
  fx.kick(unitId, ux, uy, 4, 100);
  if (tablet) {
    fx.emit(PIXELS, now, 0.24, ix, 0.95, iz, teamHex, AFK_BRICK, { sx0: 0.5, sz0: 0.5, sx1: 0.62, sz1: 0.62, rx: Math.PI / 2 - 0.5, ry: yaw, p1: PixelMode.Grid, p2: 1.8, p3: comboStep, ex0: 6 });
  } else {
    fx.emit(RAILS, now, 0.18, ix, 2.5, iz, teamHex, AFK_BRICK, { sx0: 0.34, sy0: 0.34, sz0: 2.4, rx: Math.PI / 2, ry: yaw, p1: RailMode.Solid, p2: 1.9, ex0: 2.4, ex1: 0.4, ex2: 24, ex3: 5 });
  }
  fx.emit(PLATES, now, 0.3, ix, 0.07, iz, teamHex, AFK_BRICK, { sx0: 0.3, sz0: 0.3, sx1: 1.2, sz1: 1.2, ry: yaw, p1: PlateMode.SquareRing, p2: 1.7, ex0: 3, ex1: 8, ex3: 1, easePower: 3 });
  fx.emit(PIXELS, now, 0.3, ix, 0.06, iz, teamHex, AFK_BRICK, { sx0: 0.95, sz0: 0.95, ry: yaw, p1: PixelMode.Grid, p2: 1.3, p3: comboStep + 3, ex0: 7 });
  keyChips(fx, now, ix, 0.5, iz, ux, uy, 8, 4.5, teamHex);
  fx.lights.burst(now, ix, 0.7, iz, teamHex, 2.6, 1.5, 0.3, 0.012, 3);
}

/**
 * Contact, on the server's hit: the line from the emitter to the target, brackets closing on it, a key pressed at
 * the point of contact and chips knocked loose. The swats and the combo's last shot hit harder.
 */
export function basicHit(fx: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, comboStep: number, melee: boolean, sx?: number, sy?: number): void {
  const heavy = melee || comboStep % 3 === 2;
  const size = heavy ? 1.2 : 1;
  const { ux, uy, yaw } = aimOf(dx, dy);
  const px = tx - ux * 0.34;
  const pz = ty - uy * 0.34;

  if (!melee && sx !== undefined && sy !== undefined && Math.hypot(px - sx, pz - sy) > 1.6) {
    const line = lineBetween(sx + ux * 0.7, MUZZLE_HEIGHT, sy + uy * 0.7, px, th, pz);
    fx.emit(RAILS, now, heavy ? 0.26 : 0.2, sx + ux * 0.7, MUZZLE_HEIGHT, sy + uy * 0.7, teamHex, AFK_BRICK, {
      sx0: 0.13 * size,
      sy0: 0.13 * size,
      sz0: line.length,
      ry: line.ry,
      rx: line.rx,
      p1: heavy ? RailMode.Solid : RailMode.Dotted,
      p2: 1.7,
      ex0: line.length,
      ex1: 0.34,
      ex2: 34,
    });
  }
  fx.emit(PLATES, now, heavy ? 0.4 : 0.34, tx, th, ty, teamHex, AFK_BRICK, { sx0: 0.76 * size, sz0: 0.76 * size, rx: FACE_CAMERA_RX, p1: PlateMode.Brackets, p2: 1.9, ex0: 0.56, ex1: 3.5, ex2: 0.5 });
  // the key goes down under the hit
  fx.emit(KEYCAPS, now, 0.24, px, th, pz, teamHex, AFK_KEY_WHITE, { sx0: 0.4 * size, sy0: 0.4 * size, sz0: 0.4 * size, sy1: 0.14 * size, vx: ux * 0.8, vz: uy * 0.8, ry: yaw, rx: -0.5, p2: 1.5, easePower: 4 });
  fx.sparks.starFlare(now, px, th, pz, CORE_WHITE, (melee ? 0.8 : 1.0) * size, 0.1, 2.2);
  keyChips(fx, now, tx, th, ty, ux, uy, heavy ? 12 : 7, heavy ? 6.5 : 5, teamHex);
  if (melee) {
    fx.emit(PLATES, now, 0.3, tx, 0.07, ty, teamHex, AFK_BRICK, { sx0: 0.5, sz0: 0.5, sx1: 1.3, sz1: 1.3, ry: yaw, p1: PlateMode.SquareRing, p2: 1.5, ex0: 4, easePower: 3 });
  }
  fx.lights.burst(now, px, th, pz, teamHex, heavy ? 3.0 : 2.6, heavy ? 1.9 : 1.5, 0.3, 0.012, 4);
  fx.lights.burst(now, tx + ux * 0.5, 0.4, ty + uy * 0.5, AFK_BRICK, 1.7, 0.9, 0.24, 0.012, 2);
  fx.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.24 : 0.12, tilt: heavy ? 0.18 : 0.09, life: heavy ? 0.3 : 0.22, attack: 0.2 });
  fx.triggerHitStop(targetId, now, heavy ? 0.05 : 0.028);
}
