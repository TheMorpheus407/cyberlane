// HUSH's basic attacks. Ranged: the forearm is drawn back to the ribs and driven forward like a piston; a ribbon
// of steps runs along the stroke, a tall seal stands at the emitter for the moment of the shot, and the hit is
// stamped onto the target as a rectangle. Melee: the forearm comes straight down like a hammer; a slab drops with
// it and the road cracks along a square lattice. The third shot and the second blow are the heavy ones.
import type { FxKit } from "../sudoFx/fxKit.ts";
import { pushPeakingIn } from "../sudoFx/bodyMotion.ts";
import { aimOf, strikeWeight, yawAlong } from "./layout.ts";
import { HUSH_BONE, HUSH_CANDLE, PLATE, SLAB } from "./palette.ts";
import { candleLight, chips, dust, embers, impactFlash, slab, standing } from "./shapes.ts";

/** While the emitter locks before a shot: a small frame closes on it and candle light gathers. */
export function basicPrep(fx: FxKit, now: number, unitId: number, mx: number, mh: number, my: number, teamHex: number, progress: number): void {
  const p = Math.max(0, Math.min(1, progress));
  const size = 0.62 - 0.26 * p;
  fx.emit("hushPanels", now, 0.09, mx, mh - size / 2, my, teamHex, HUSH_BONE, { sx0: size, sy0: size, sz0: 1, p1: SLAB.frame, p2: 1.0 + 0.4 * p, p3: 1, ex0: 0.07, tag: 1000 + unitId });
  fx.lights.hold(now, 1000 + unitId, mx, mh, my, HUSH_CANDLE, 2.0, 0.6 * p, 0.08, 1);
}

/** The draw-back: his body gives a little against the aim and is back upright when the piston fires. */
export function basicRangedWindup(fx: FxKit, now: number, unitId: number, _ox: number, _oy: number, dx: number, dy: number, _teamHex: number, comboStep: number, releaseIn: number): void {
  const { ux, uy } = aimOf(dx, dy);
  const w = strikeWeight(comboStep, false);
  fx.motion.push(unitId, now, pushPeakingIn(releaseIn * 0.7, releaseIn * 0.3 + 0.05, { dirX: -ux, dirZ: -uy, slide: w.heavy ? 0.06 : 0.035, tilt: w.heavy ? 0.035 : 0.02 }));
}

export function basicRangedRelease(fx: FxKit, now: number, unitId: number, _ox: number, _oy: number, mx: number, mh: number, my: number, dx: number, dy: number, teamHex: number, comboStep: number): void {
  const { ux, uy, yaw } = aimOf(dx, dy);
  const w = strikeWeight(comboStep, false);
  // A heavy man gives a hand's width, quickly, and comes back slowly.
  fx.motion.push(unitId, now, { dirX: -ux, dirZ: -uy, slide: w.recoil, tilt: w.recoil * 0.6, life: 0.36, attack: 0.14 });
  fx.kick(unitId, -ux, -uy, w.heavy ? 3.2 : 1.8, 90);

  // The stroke of the piston: steps from his ribs to the emitter, the tallest at the muzzle.
  const len = 1.5 * w.scale;
  fx.emit("hushPanels", now, w.heavy ? 0.4 : 0.32, mx - ux * len * 0.5, mh - 0.3, my - uy * len * 0.5, teamHex, HUSH_BONE, {
    sx0: len,
    sy0: 0.72 * w.scale,
    sz0: 1,
    ry: yawAlong(ux, uy),
    p1: SLAB.steps,
    p2: 1.2,
    ex0: w.steps,
  });

  // The seal at the muzzle: a tall rectangle that stands for the moment of the shot, and a second one for the heavy shot.
  const sealH = 1.8 * w.scale;
  standing(fx, now, w.heavy ? 0.34 : 0.26, mx + ux * 0.28, mh - sealH * 0.5, my + uy * 0.28, 0.85 * w.scale, sealH, yaw, teamHex, 1.14, { p1: SLAB.frame, ex0: 0.09, ex3: 1, easePower: 3.5 });
  if (w.heavy) {
    standing(fx, now + 0.03, 0.3, mx + ux * 0.8, mh - sealH * 0.36, my + uy * 0.8, 0.44, sealH * 0.72, yaw, teamHex, 1.2, { p1: SLAB.grille, ex0: 0.15, ex1: 1, ex3: 1, easePower: 3.5 });
  }
  chips(fx, now, mx, mh, my, ux, uy, w.heavy ? 7 : 4, teamHex, 3.4, 1.1);
  candleLight(fx, now, mx + ux * 0.3, mh, my + uy * 0.3, w.heavy ? 3.0 : 2.5, w.heavy ? 1.8 : 1.4, 0.3, 0.012, 3);
}

/**
 * The shot in flight: a heavy slab with a ribbon of steps behind it, at the point the game flies the shot to, so
 * it arrives on the server's hit. Both are held from frame to frame.
 */
export function basicShotFlight(fx: FxKit, now: number, shotId: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number): void {
  const tag = 6000 + shotId * 2;
  fx.emit("hushSlabs", now, 0.09, x - ux * 0.45, h - 0.3, y - uy * 0.45, teamHex, HUSH_BONE, { sx0: 0.5, sy0: 0.6, sz0: 0.95, ry: Math.atan2(ux, uy), p1: SLAB.monolith, p2: 1.3, p3: 1, tag });
  fx.emit("hushPanels", now, 0.09, x - ux * 1.75, h - 0.3, y - uy * 1.75, teamHex, HUSH_BONE, { sx0: 1.7, sy0: 0.6, sz0: 1, ry: yawAlong(ux, uy), p1: SLAB.steps, p2: 1.2, p3: 1, ex0: 5, tag: tag + 1 });
  fx.lights.hold(now, tag, x, h, y, HUSH_CANDLE, 2.4, 1.2, 0.09, 3);
}

/** Height above the road at which the falling slab stops: over the head of whoever is struck. */
const HAMMER_STOP = 2.0;
const HAMMER_FALL = 0.11;

/** He raises the forearm: his body leans into the blow so that it is furthest forward on the hit. */
export function basicMeleeWindup(fx: FxKit, now: number, unitId: number, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number, releaseIn: number): void {
  const { ux, uy, yaw } = aimOf(dx, dy);
  const w = strikeWeight(comboStep, true);
  fx.motion.push(unitId, now, pushPeakingIn(releaseIn, 0.3, { dirX: ux, dirZ: uy, slide: 0.1, tilt: w.heavy ? 0.09 : 0.06 }));
  // The slab that will fall hangs high over the place of the blow for the length of the wind-up.
  standing(fx, now, releaseIn + 0.03, ox + ux * 1.2, 3.3, oy + uy * 1.2, 0.9 * w.scale, 0.6 * w.scale, yaw, teamHex, 1.0, { p1: SLAB.frame, ex0: 0.08, p2: 0.95 });
}

/**
 * The blow. Attacker and target stand body to body, so nothing of it is drawn on them: the slab falls to just
 * above their heads, its trail stands over it, and the road answers beside them, where slabs are thrown up and
 * the cracks run out from under their rings.
 */
export function basicMeleeRelease(fx: FxKit, now: number, unitId: number, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number, stepped: boolean): void {
  const { ux, uy, nx, ny, yaw } = aimOf(dx, dy);
  const w = strikeWeight(comboStep, true);
  // Without a wind-up seen (another player's HUSH) the lean can only follow the blow, so it stays small.
  if (!stepped) fx.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: 0.05, tilt: 0.05, life: 0.3, attack: 0.2 });
  fx.kick(unitId, 0, 1, w.heavy ? 4.4 : 3.0, 110);
  const px = ox + ux * 1.2;
  const pz = oy + uy * 1.2;

  const drop = 1.5;
  slab(fx, now, HAMMER_FALL, px, HAMMER_STOP + drop, pz, 0.95 * w.scale, 0.8 * w.scale, 0.55 * w.scale, yaw, teamHex, { vy: -drop / HAMMER_FALL, ex3: 1, p2: 1.3 });
  standing(fx, now, 0.34, px, HAMMER_STOP, pz, 0.8 * w.scale, 2.2, yaw, teamHex, 1.0, { p1: SLAB.light, ex0: 1.2, p2: 1.3 });
  fx.schedule(now + HAMMER_FALL, (at) => {
    slab(fx, at, 0.2, px, HAMMER_STOP, pz, 0.95 * w.scale, 0.8 * w.scale, 0.55 * w.scale, yaw, teamHex, { sy1: 0.45 * w.scale, easePower: 3, p2: 1.2 });
    fx.emit("hushPlates", at, w.heavy ? 1.3 : 1.0, px, 0.09, pz, teamHex, HUSH_BONE, { sx0: 4.6 * w.scale, sy0: 1, sz0: 4.6 * w.scale, ry: yaw, p1: PLATE.crack, p2: 1.25, ex0: 0.34, ex1: w.heavy ? 0.8 : 0.6 });
    // The road gives on both sides of the blow: a slab is thrown up left and right, taller for the heavy blow.
    for (const side of [1, -1]) {
      const hgt = (w.heavy ? 1.2 : 0.75) * (side === 1 ? 1 : 0.8);
      slab(fx, at, 0.5, px + nx * side * 1.7, 0.02, pz + ny * side * 1.7, 0.75, hgt, 0.34, yaw, teamHex, { sy0: 0.08, sy1: hgt, easePower: 5, ex3: 1, p2: 1.2 });
    }
    dust(fx, at, px, pz, 2.2 * w.scale, w.heavy ? 14 : 9);
    candleLight(fx, at, px, 0.8, pz, 3.4, w.heavy ? 2.0 : 1.6, 0.42, 0.012, 3);
  });
}

/**
 * Contact, on the server's hit: a rectangle stamped onto the struck body from a little too large to exact (over
 * its head for a blow from above), its mark on the road under it, chips thrown on past the target. Heavy hits add
 * the grille and a longer hold.
 */
export function basicHit(fx: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, comboStep: number, melee: boolean): void {
  const { ux, uy, yaw } = aimOf(dx, dy);
  const w = strikeWeight(comboStep, melee);
  const sealW = (melee ? 1.15 : 0.95) * w.scale;
  const sealH = (melee ? 0.95 : 1.3) * w.scale;
  const px = tx - ux * 0.3;
  const pz = ty - uy * 0.3;

  standing(fx, now, w.heavy ? 0.36 : 0.28, px, melee ? th + 0.75 : th - sealH * 0.5, pz, sealW * 1.28, sealH * 1.28, yaw, teamHex, 1 / 1.28, { p1: SLAB.frame, ex0: 0.1, ex3: 1, easePower: 4 });
  if (w.heavy) {
    standing(fx, now, 0.3, px, melee ? th + 0.9 : th - sealH * 0.34, pz, sealW * 0.7, sealH * 0.68, yaw, teamHex, 1.1, { p1: SLAB.grille, ex0: 0.16, ex1: 1, ex3: 1 });
  }
  if (!melee) {
    fx.emit("hushPlates", now, w.heavy ? 0.9 : 0.7, tx, 0.09, ty, teamHex, HUSH_BONE, { sx0: 1.25 * w.scale, sy0: 1, sz0: 1.7 * w.scale, ry: yaw, p1: PLATE.stamp, p2: 1.15, ex0: 0.24, ex3: 1 });
  }
  impactFlash(fx, now, px, melee ? th + 0.9 : th, pz, w.heavy ? 1.0 : 0.75);
  chips(fx, now, tx, th, ty, ux, uy, w.heavy ? 11 : 7, teamHex, w.heavy ? 5.2 : 4.2);
  embers(fx, now, tx, ty, 0.9, w.heavy ? 9 : 6, teamHex, 1.3, 0.5);
  candleLight(fx, now, px, th, pz, w.heavy ? 3.2 : 2.6, w.heavy ? 2.0 : 1.6, 0.34, 0.012, 4);
  fx.lights.burst(now, tx + ux * 0.5, 0.4, ty + uy * 0.5, teamHex, 1.8, 0.9, 0.26, 0.015, 2);

  fx.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: w.heavy ? 0.24 : 0.12, tilt: w.heavy ? 0.16 : 0.08, life: w.heavy ? 0.3 : 0.22, attack: 0.2 });
  fx.triggerHitStop(targetId, now, w.hitStop);
}
