// MVP's basic attack (`docs/characters/mvp.md`): from an arabesque she fires a spinning toothed brass gear out of
// the music-box emitter on her right forearm; it leaves a dotted escapement trail and lands in a burst of
// clockwork. Up close she whips through a pirouette, and the feather-plates of her tutu are the blade.
import { pushPeakingIn } from "../sudoFx/bodyMotion.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { aimOf, FACE_CAMERA, gear, rack, ring } from "./draw.ts";
import { MVP_BRASS, MVP_IVORY } from "./palette.ts";
import { GEAR, RACK, RING } from "./shaders.ts";

/** Light and tagged shapes of her kit use tags from here up, clear of the other kits' (SUDO: 1000 + unit). */
export const MVP_TAG = 20000;

/** Small cogs and chips thrown off a strike, mostly along `ux`/`uy`. */
export function cogChips(fx: FxKit, now: number, x: number, h: number, z: number, ux: number, uy: number, count: number, speed: number, teamHex: number): void {
  for (let i = 0; i < fx.scaledCount(count); i++) {
    const a = Math.atan2(ux, uy) + (Math.random() - 0.5) * 1.9;
    const v = speed * (0.45 + Math.random() * 0.75);
    fx.sparks.emit(
      now,
      i % 3 === 0 ? SparkKind.Streak : SparkKind.Diamond,
      x,
      h + (Math.random() - 0.5) * 0.2,
      z,
      Math.sin(a) * v,
      1.2 + Math.random() * 2.4,
      Math.cos(a) * v,
      i % 5 === 0 ? teamHex : i % 4 === 0 ? MVP_IVORY : MVP_BRASS,
      0.09 + Math.random() * 0.08,
      0.3 + Math.random() * 0.25,
      1.6,
    );
  }
}

/** Wind-up: a small gear ratchets tooth by tooth on the emitter, faster as the shot comes due. */
export function basicPrep(fx: FxKit, now: number, unitId: number, mx: number, mh: number, my: number, teamHex: number, progress: number): void {
  const p = Math.max(0, Math.min(1, progress));
  gear(fx, now, 0.09, mx, mh, my, teamHex, {
    style: GEAR.ring,
    size: 0.3 - 0.06 * p,
    teeth: 10,
    speed: 10 + 16 * p,
    ratchet: true,
    tilt: FACE_CAMERA,
    hdr: 1.0 + 0.4 * p,
    tag: MVP_TAG + unitId,
  });
  fx.lights.hold(now, MVP_TAG + unitId, mx, mh, my, MVP_BRASS, 1.8, 0.6 * p, 0.08, 1);
}

/**
 * Release of a shot: the escapement lets go. A ring of pins jumps off the emitter, a gear leaves along the aim;
 * the third shot of the combo throws a larger wheel and rings a chime around her.
 */
export function basicRangedRelease(fx: FxKit, now: number, unitId: number, ox: number, oy: number, mx: number, mh: number, my: number, dx: number, dy: number, teamHex: number, comboStep: number): void {
  const { ux, uy, yaw } = aimOf(dx, dy);
  const finisher = comboStep % 3 === 2;
  const turn = comboStep % 2 === 0 ? 1 : -1;
  fx.motion.push(unitId, now, { dirX: -ux, dirZ: -uy, slide: finisher ? 0.09 : 0.05, tilt: finisher ? 0.07 : 0.04, life: 0.2 });

  gear(fx, now, 0.24, mx, mh, my, teamHex, { style: GEAR.pins, size: 0.26, size1: finisher ? 0.95 : 0.7, teeth: 12, tilt: FACE_CAMERA, hdr: 1.3, ease: 3.2 });
  gear(fx, now, finisher ? 0.26 : 0.2, mx + ux * 0.2, mh, my + uy * 0.2, teamHex, {
    style: GEAR.wheel,
    size: finisher ? 0.5 : 0.38,
    teeth: finisher ? 14 : 10,
    speed: 46 * turn,
    tilt: 0.3,
    yaw,
    vx: ux * 14,
    vz: uy * 14,
    hdr: 1.35,
  });
  rack(fx, now, 0.3, mx, mh, my, teamHex, { style: RACK.ticks, length: finisher ? 3.4 : 2.6, width: 0.16, count: finisher ? 9 : 7, yaw, hdr: 1.2 });
  if (finisher) {
    ring(fx, now, 0.42, ox, 0.12, oy, teamHex, { style: RING.chime, radius: 0.7, radius1: 1.9, count: 24, hdr: 1.1, ease: 3.0 });
  }

  fx.sparks.starFlare(now, mx, mh, my, MVP_IVORY, finisher ? 0.62 : 0.44, 0.1, 1.9);
  cogChips(fx, now, mx, mh, my, ux, uy, finisher ? 9 : 5, 4.2, teamHex);
  fx.lights.burst(now, mx, mh, my, MVP_BRASS, 2.2, finisher ? 1.5 : 1.1, 0.26, 0.015, 3);
}

/** Wind-up of the pirouette: she steps in so that she is furthest forward on the hit, `releaseIn` seconds from now. */
export function basicMeleeWindup(fx: FxKit, now: number, unitId: number, dx: number, dy: number, releaseIn: number): void {
  const { ux, uy } = aimOf(dx, dy);
  fx.motion.push(unitId, now, pushPeakingIn(releaseIn, 0.22, { dirX: ux, dirZ: uy, slide: 0.24, tilt: 0.08, lift: 0.05 }));
}

/**
 * The pirouette: her tutu's plates sweep once around her at hip height, in the direction she turns (the second
 * hit of the combo turns the other way), with a thin chime line outside them.
 */
export function basicMeleeRelease(fx: FxKit, now: number, unitId: number, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number, stepped: boolean): void {
  const { ux, uy, yaw } = aimOf(dx, dy);
  const turn = comboStep % 2 === 1 ? -1 : 1;
  if (!stepped) fx.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: 0.1, tilt: 0.06, life: 0.24, attack: 0.2 });
  const cx = ox + ux * 0.25;
  const cz = oy + uy * 0.25;

  ring(fx, now, 0.36, cx, 1.02, cz, teamHex, {
    style: RING.plates,
    radius: 1.35,
    radius1: 1.95,
    count: 16,
    share: 0.86,
    wipe: "around",
    yaw: yaw + Math.PI + (turn > 0 ? 0 : Math.PI * 0.3),
    spin: 7.5 * turn,
    tilt: 0.1 * turn,
    hdr: 1.25,
    ease: 3.0,
  });
  ring(fx, now, 0.28, cx, 0.98, cz, teamHex, { style: RING.chime, radius: 1.7, radius1: 2.3, count: 32, share: 0.6, wipe: "around", yaw: yaw + Math.PI, spin: 9 * turn, hdr: 1.0 });

  for (let i = 0; i < fx.scaledCount(8); i++) {
    const a = yaw + turn * (i / 8) * Math.PI * 1.6 - Math.PI * 0.8 * turn;
    fx.sparks.emit(now, SparkKind.Streak, cx + Math.sin(a) * 1.7, 1.0, cz + Math.cos(a) * 1.7, Math.cos(a) * 5 * turn, 0.6, -Math.sin(a) * 5 * turn, i % 3 === 0 ? teamHex : MVP_BRASS, 0.1, 0.28, 1.6);
  }
  fx.lights.burst(now, ox + ux * 0.7, 1.05, oy + uy * 0.7, MVP_BRASS, 2.5, 1.4, 0.36, 0.015, 3);
}

/**
 * Contact, on the server's hit: a gear bursts open on the near side of the target and ratchets two teeth on,
 * pins fly outward, and for a shot the escapement trail stands for a moment between her and the target.
 */
export function basicHit(fx: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, comboStep: number, melee: boolean, sx?: number, sy?: number): void {
  const heavy = melee || comboStep % 3 === 2;
  const scale = heavy ? 1.2 : 1.0;
  const { ux, uy } = aimOf(dx, dy);
  const px = tx - ux * 0.3;
  const pz = ty - uy * 0.3;

  if (!melee && sx !== undefined && sy !== undefined) {
    const dist = Math.hypot(px - sx, pz - sy);
    if (dist > 1.6) {
      const lx = (px - sx) / dist;
      const lz = (pz - sy) / dist;
      rack(fx, now, 0.34, sx + lx * 0.8, th, sy + lz * 0.8, teamHex, { style: RACK.ticks, length: dist - 0.9, width: 0.15, count: Math.round((dist - 0.9) * 2.6), yaw: Math.atan2(lx, lz), hdr: 1.15 });
    }
  }

  gear(fx, now, heavy ? 0.4 : 0.32, px, th, pz, teamHex, { style: GEAR.wheel, size: 0.26 * scale, size1: 0.56 * scale, teeth: heavy ? 14 : 10, speed: 9, ratchet: true, tilt: FACE_CAMERA, hdr: 1.3, ease: 3.4 });
  gear(fx, now, heavy ? 0.34 : 0.28, px, th, pz, teamHex, { style: GEAR.pins, size: 0.4 * scale, size1: 0.95 * scale, teeth: heavy ? 16 : 12, tilt: FACE_CAMERA, hdr: 1.1, ease: 3.0 });
  if (heavy) {
    ring(fx, now, 0.4, tx, 0.1, ty, teamHex, { style: RING.rim, radius: 0.6, radius1: 1.25, count: 18, spin: 2.2, hdr: 1.0, ease: 3.0 });
  }
  fx.sparks.starFlare(now, px, th, pz, MVP_IVORY, (melee ? 0.9 : 1.1) * scale, heavy ? 0.13 : 0.11, 2.2);
  cogChips(fx, now, tx, th, ty, ux, uy, heavy ? 16 : 10, heavy ? 8.5 : 7, teamHex);
  fx.sparks.embers(now, tx, ty, 1.0, MVP_BRASS, teamHex, fx.scaledCount(heavy ? 5 : 3), 0.7, 0.4);

  fx.lights.burst(now, px, th, pz, MVP_BRASS, heavy ? 3.0 : 2.6, heavy ? 1.9 : 1.6, 0.34, 0.015, 4);
  fx.lights.burst(now, tx + ux * 0.5, 0.4, ty + uy * 0.5, teamHex, 1.7, 0.9, 0.26, 0.015, 3);

  fx.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.24 : 0.12, tilt: heavy ? 0.18 : 0.09, life: heavy ? 0.3 : 0.22, attack: 0.2 });
  fx.triggerHitStop(targetId, now, heavy ? 0.05 : 0.028);
}
