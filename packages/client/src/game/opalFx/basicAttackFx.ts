// OPAL's basic attack (`docs/characters/opal.md`, "In the match"). Ranged: a silky ribbon leaves the atomiser as
// her arm stands on its diagonal, an oval prism spear opens at the nozzle with a few mist dots, and the hit is an
// oval mirror frame that opens round the contact with one glint. Up close: one level plane of glass across her
// front. She does not move with any of it: no recoil, no step. Her stillness is the gesture.
import type { FxKit } from "../sudoFx/fxKit.ts";
import { aimOf, CAMERA_LEAN, ICE, LILAC, LINE, mist, ovalFrame, PEARL, POOL } from "./pools.ts";

const CORE_WHITE = 0xffffff;

/** The nozzle's spear: it opens at the muzzle and stretches along the aim while the build's shot leaves through it. */
function muzzleSpear(fx: FxKit, now: number, x: number, h: number, z: number, yaw: number, ux: number, uy: number, length: number, girth: number, teamHex: number, life: number): void {
  fx.emit(POOL.spear, now, life, x - ux * 0.1, h, z - uy * 0.1, teamHex, LILAC, {
    sx0: girth,
    sy0: girth,
    sz0: length * 0.35,
    sx1: girth * 0.7,
    sy1: girth * 0.7,
    sz1: length,
    vx: ux * 2.2,
    vz: uy * 2.2,
    ry: yaw,
    p1: 0.06,
    p2: 1.25,
    ex0: 0.3,
    easePower: 3,
  });
}

/** While she raises the atomiser: a small oval gathers at the nozzle. */
export function basicPrep(fx: FxKit, now: number, unitId: number, mx: number, mh: number, my: number, teamHex: number, progress: number): void {
  const p = Math.max(0, Math.min(1, progress));
  fx.emit(POOL.frame, now, 0.09, mx, mh, my, teamHex, LILAC, {
    sx0: 0.26 - 0.1 * p,
    p1: -1,
    p2: 0.9 + 0.4 * p,
    p3: LINE.whole,
    ex0: 0.2,
    ex2: 0.4,
    tag: 1000 + unitId,
  });
  fx.lights.hold(now, 1000 + unitId, mx, mh, my, PEARL, 1.6, 0.5 * p, 0.08, 1);
}

/**
 * Ranged release. Step 1 is the plain diagonal, step 2 mirrors the ribbon and doubles the oval, step 3 (the
 * finisher) flanks the spear with two thin ones and opens the tall oval.
 */
export function basicRangedRelease(fx: FxKit, now: number, mx: number, mh: number, my: number, dx: number, dy: number, teamHex: number, comboStep: number): void {
  const { ux, uy, nx, ny, yaw } = aimOf(dx, dy);
  const step = comboStep % 3;
  const side = step === 1 ? -1 : 1;
  const finisher = step === 2;

  // The ribbon leaves the nozzle to the side and swings back, as silk drawn off the bottle; it never crosses her.
  fx.emit(POOL.ribbon, now, finisher ? 0.62 : 0.52, mx, mh + 0.02, my, teamHex, LILAC, {
    sx0: 0.13 * side,
    sy0: 1,
    sz0: 0.9,
    sx1: 0.2 * side,
    sz1: finisher ? 1.8 : 1.4,
    ry: yaw + (Math.PI / 2 + 0.5) * side,
    vry: 1.1 * side,
    rz: 0.22 * side,
    p1: -1,
    p2: 1.1,
    p3: LINE.drawn,
    ex0: 0.2,
    ex1: 1,
    ex2: 1,
    easePower: 2.4,
  });

  muzzleSpear(fx, now, mx, mh, my, yaw, ux, uy, finisher ? 1.7 : 1.3, finisher ? 0.3 : 0.24, teamHex, finisher ? 0.3 : 0.24);
  if (finisher) {
    for (const s of [-1, 1] as const) {
      muzzleSpear(fx, now + 0.03, mx + nx * 0.22 * s, mh, my + ny * 0.22 * s, yaw + 0.1 * s, ux, uy, 1.1, 0.12, teamHex, 0.26);
    }
  }

  ovalFrame(fx, now, 0.3, mx + ux * 0.15, mh, my + uy * 0.15, yaw, 0.14, finisher ? 0.5 : 0.36, teamHex);
  if (step >= 1) ovalFrame(fx, now + 0.04, 0.3, mx + ux * 0.4, mh, my + uy * 0.4, yaw, 0.1, finisher ? 0.34 : 0.24, teamHex, { p1: 0.8 });

  mist(fx, now, mx + ux * 0.3, mh, my + uy * 0.3, ux * 2.6, uy * 2.6, finisher ? 7 : 5, 0.16, 0.6);
  fx.sparks.starFlare(now, mx, mh, my, CORE_WHITE, finisher ? 0.36 : 0.26, 0.1, 1.6);
  fx.lights.burst(now, mx, mh, my, PEARL, 2.0, finisher ? 1.3 : 1.0, 0.3, 0.02, 2);
}

/**
 * Melee release: one level sheet of glass that crosses her front from one side to the other at constant speed.
 * Step 2 crosses back the other way and a hand lower.
 */
export function basicMeleeRelease(fx: FxKit, now: number, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number): void {
  const { ux, uy, yaw } = aimOf(dx, dy);
  const second = comboStep % 2 === 1;
  const side = second ? -1 : 1;
  const h = second ? 0.98 : 1.2;
  const reach = second ? 2.5 : 2.35;
  fx.emit(POOL.plane, now, 0.34, ox, h, oy, teamHex, LILAC, {
    sx0: reach * side,
    sy0: 1,
    sz0: reach,
    ry: yaw,
    p2: 1.6,
    ex0: 1,
    ex1: 0.5,
    easePower: 1,
  });
  // A hairline at the cut's height on the far side says where the plane ended.
  fx.emit(POOL.ribbon, now + 0.14, 0.3, ox + ux * reach * 0.86, h, oy + uy * reach * 0.86, teamHex, LILAC, {
    sx0: 0.05,
    sy0: 1,
    sz0: 1.5,
    ry: yaw + (Math.PI / 2) * side,
    p1: 0.1,
    p2: 1.2,
    p3: LINE.drawn,
    ex1: 1,
  });
  mist(fx, now + 0.08, ox + ux * 1.5, h, oy + uy * 1.5, ux * 1.2, uy * 1.2, 4, 0.9, 0.5);
  fx.lights.burst(now, ox + ux * 1.2, h, oy + uy * 1.2, PEARL, 2.4, 1.2, 0.34, 0.02, 3);
}

/**
 * Contact on the server's hit: the oval mirror frame opens round the struck spot, facing the match camera (facing
 * the attacker it would be seen edge-on along the lane), with the glass flashing once inside it. Finishers and melee hits open wider and hold the target for a moment.
 */
export function basicHit(fx: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, comboStep: number, melee: boolean): void {
  const { ux, uy, nx, ny, yaw } = aimOf(dx, dy);
  const heavy = melee || comboStep % 3 === 2;
  const side = ux >= 0 ? -1 : 1;
  const size = heavy ? 1.25 : 1.0;
  const px = tx - ux * 0.3;
  const pz = ty - uy * 0.3;

  ovalFrame(fx, now, heavy ? 0.4 : 0.34, tx, th, ty, 0, size * 0.4, size, teamHex, { rx: CAMERA_LEAN });
  fx.emit(POOL.mirror, now, 0.22, tx, th, ty, teamHex, LILAC, { sx0: size * 0.45, sx1: size * 0.9, rx: CAMERA_LEAN, p2: 1.3, ex0: 0.3, easePower: 3.2 });
  if (heavy) ovalFrame(fx, now + 0.05, 0.36, tx, th, ty, 0, size * 0.7, size * 1.35, teamHex, { rx: CAMERA_LEAN, p1: 0.75, p2: 1.1, ex0: 0.6 });
  if (melee) {
    // The cut's line through the target, level.
    fx.emit(POOL.ribbon, now, 0.22, tx - nx * 0.9, th, ty - ny * 0.9, teamHex, LILAC, { sx0: 0.06, sy0: 1, sz0: 1.8, ry: yaw + Math.PI / 2, p1: 0.2, p2: 1.3, p3: LINE.drawn, ex1: 1 });
  }
  // The glint sits where her emblem has its highlight: on the upper edge of the oval, on the attacker's side.
  fx.sparks.starFlare(now, tx + side * size * 0.3, th + size * 0.5, ty, CORE_WHITE, heavy ? 0.42 : 0.3, 0.1, 1.8);
  mist(fx, now, tx, th, ty, ux * 1.6, uy * 1.6, heavy ? 7 : 4, 0.4, 0.65);
  if (heavy) fx.sparks.burst(now, tx, th, ty, PEARL, ICE, fx.scaledCount(6), 6.5, { x: ux, y: 0.3, z: uy, coneSpread: 0.7 }, 0.8, 1.5);

  fx.lights.burst(now, px, th, pz, PEARL, heavy ? 2.8 : 2.4, heavy ? 1.6 : 1.3, 0.34, 0.015, 4);
  fx.lights.burst(now, tx + ux * 0.5, 0.4, ty + uy * 0.5, teamHex, 1.7, 0.8, 0.26, 0.015, 3);

  fx.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.2 : 0.1, tilt: heavy ? 0.16 : 0.08, life: heavy ? 0.3 : 0.22, attack: 0.2 });
  fx.triggerHitStop(targetId, now, heavy ? 0.05 : 0.028);
}
