// MAGPIE's basic attack (`docs/characters/magpie.md`, "In the match"). At range she drags DOLORES wide back and
// hurls it forward and high: a saw-toothed arc stands over her right shoulder, the fist clanks, welding sparks
// fall. Up close DOLORES comes from low right across and up: the arc rises through the target, the pavement
// cracks under it. The third shot and every melee hit are the heavy ones.
import { pushPeakingIn } from "../sudoFx/bodyMotion.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { GROUND, RUST, SPARK_YELLOW } from "./palette.ts";
import { aimOf, chips, gearFlash, mark, swing, weldGlare, weldSparks } from "./scrap.ts";

const UPRIGHT = Math.PI / 2;

/** The arc sputters at DOLORES's knuckles while she winds up. */
export function basicPrep(fx: FxKit, now: number, unitId: number, mx: number, mh: number, my: number, _teamHex: number, progress: number): void {
  const p = Math.max(0, Math.min(1, progress));
  // An arc welder strikes unevenly: most frames a flicker, now and then a spark that drops.
  if (Math.random() < 0.55) fx.sparks.starFlare(now, mx, mh, my, SPARK_YELLOW, 0.22 + 0.2 * p * Math.random(), 0.05, 2.0);
  if (Math.random() < 0.3) weldSparks(fx, now, mx, mh, my, 0, -0.2, 0, 1, 2.5, 0.5);
  fx.lights.hold(now, 2000 + unitId, mx, mh, my, RUST, 2.0, 0.5 + 0.5 * p, 0.08, 1);
}

/**
 * Ranged release. Step 0: the overhand heave, an arc standing over her right shoulder from behind to the front.
 * Step 1: the underhand sling, a flat arc at hip height from her right. Step 2: the crooked hook, a tilted arc
 * across her front with a second, smaller one against it.
 */
export function basicRangedRelease(fx: FxKit, now: number, unitId: number, ox: number, oy: number, mx: number, mh: number, my: number, dx: number, dy: number, teamHex: number, comboStep: number): void {
  const { ux, uy, nx, ny, yaw } = aimOf(dx, dy);
  const step = comboStep % 3;
  const finisher = step === 2;
  // DOLORES is heavy: the throw pulls her forward after it instead of kicking her back.
  fx.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: finisher ? 0.14 : 0.08, tilt: finisher ? 0.14 : 0.08, life: 0.3, attack: 0.3 });
  const sx = ox + nx * 0.42;
  const sz = oy + ny * 0.42;
  if (step === 0) {
    swing(fx, now, 0.42, sx, 1.0, sz, teamHex, { yaw, pitch: -UPRIGHT + 0.25, roll: UPRIGHT - 0.14, dir: -1, radius: 1.28, carry: 0.5, hdr: 1.4 });
  } else if (step === 1) {
    swing(fx, now, 0.4, ox + nx * 0.2, 0.8, oy + ny * 0.2, teamHex, { yaw: yaw + 0.5, pitch: 0, roll: 0.22, dir: -1, radius: 1.35, carry: 0.6 });
  } else {
    swing(fx, now, 0.48, ox, 1.2, oy, teamHex, { yaw: yaw + 0.25, pitch: 0, roll: -0.36, dir: -1, radius: 1.6, carry: 0.7, hdr: 1.45 });
    swing(fx, now + 0.04, 0.36, ox, 1.05, oy, teamHex, { yaw: yaw - 0.4, pitch: 0, roll: 0.3, dir: 1, radius: 1.0, carry: 0.5 });
  }
  // The clank at the knuckles: a small gear across the line of fire, the glare, sparks thrown ahead that fall.
  gearFlash(fx, now, 0.22, mx, mh, my, teamHex, 0.22, finisher ? 0.7 : 0.52, yaw, UPRIGHT, 9);
  weldGlare(fx, now, mx, mh, my, finisher ? 0.75 : 0.55);
  weldSparks(fx, now, mx, mh, my, ux, 0.35, uy, finisher ? 14 : 9, finisher ? 9 : 7.5, 0.55);
  chips(fx, now, sx, 1.5, sz, -ux * 0.4, 0.6, -uy * 0.4, finisher ? 5 : 3, 3.5, teamHex);
}

/** Wind-up of the uppercut: she steps in so that she is furthest forward on the hit, `releaseIn` seconds from now. */
export function basicMeleeWindup(fx: FxKit, now: number, unitId: number, dx: number, dy: number, releaseIn: number): void {
  const { ux, uy } = aimOf(dx, dy);
  fx.motion.push(unitId, now, pushPeakingIn(releaseIn, 0.3, { dirX: ux, dirZ: uy, slide: 0.34, tilt: 0.2 }));
}

/**
 * Melee release. First hit: the uppercut, an arc standing in the line of the punch that rises from the road in
 * front of her. Second hit: the right hook, a flat arc at chest height from her right across.
 */
export function basicMeleeRelease(fx: FxKit, now: number, unitId: number, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number, stepped: boolean): void {
  const { ux, uy, nx, ny, yaw } = aimOf(dx, dy);
  const hook = comboStep % 2 === 1;
  // Without a wind-up seen (another player's MAGPIE) the step can only follow the punch, so it stays small.
  if (!stepped) fx.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: 0.14, tilt: 0.12, life: 0.28, attack: 0.2 });
  const cx = ox + ux * 0.5 + nx * 0.22;
  const cz = oy + uy * 0.5 + ny * 0.22;
  if (hook) {
    swing(fx, now, 0.4, ox + ux * 0.2, 1.2, oy + uy * 0.2, teamHex, { yaw: yaw - 0.15, pitch: 0, roll: 0.2, dir: -1, radius: 1.6, carry: 0.8, hdr: 1.4 });
  } else {
    swing(fx, now, 0.42, cx, 0.95, cz, teamHex, { yaw, pitch: -0.95, roll: UPRIGHT + 0.2, dir: 1, radius: 1.2, carry: 0.7, hdr: 1.4 });
    // Her boot grinds the road as she drives up through the punch.
    weldSparks(fx, now, ox + nx * 0.15, 0.1, oy + ny * 0.15, -ux, 0.5, -uy, 5, 4, 0.6);
  }
  fx.lights.burst(now, cx, 1.2, cz, RUST, 2.6, 1.3, 0.34, 0.015, 3);
}

/**
 * Contact, on the server's hit: a gear bites at the near side of the target, sparks and chips are thrown past it,
 * and under a heavy hit the pavement cracks. Hit-stop and the target's recoil go with it.
 */
export function basicHit(fx: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, comboStep: number, melee: boolean): void {
  const heavy = melee || comboStep % 3 === 2;
  const { ux, uy, yaw } = aimOf(dx, dy);
  const px = tx - ux * 0.34;
  const pz = ty - uy * 0.34;
  const size = heavy ? 1.2 : 1;

  gearFlash(fx, now, heavy ? 0.3 : 0.24, px, th, pz, teamHex, 0.3 * size, (melee ? 0.95 : 0.8) * size, yaw, Math.PI * 0.36, heavy ? 7 : 5);
  weldGlare(fx, now, px, th, pz, (melee ? 0.95 : 0.75) * size, heavy ? 0.13 : 0.1);
  weldSparks(fx, now, px, th, pz, ux, melee ? 0.9 : 0.4, uy, heavy ? 16 : 10, heavy ? 10 : 8, 0.6);
  chips(fx, now, tx, th, ty, ux, 0.5, uy, heavy ? 7 : 4, heavy ? 6 : 4.5, teamHex);
  if (heavy) {
    mark(fx, now, 1.1, tx, ty, teamHex, GROUND.crater, 0.95, 0.95, Math.random() * Math.PI * 2);
    fx.sparks.embers(now, tx, ty, 0.7, RUST, SPARK_YELLOW, fx.scaledCount(4), 0.7, 0.2);
  }
  fx.lights.burst(now, px, th, pz, teamHex, heavy ? 3.0 : 2.6, heavy ? 1.8 : 1.4, 0.3, 0.012, 4);

  // An uppercut lifts what it hits; a shot shoves it.
  fx.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.24 : 0.12, lift: melee ? 0.16 : 0, tilt: heavy ? 0.2 : 0.1, life: heavy ? 0.32 : 0.22, attack: 0.2 });
  fx.triggerHitStop(targetId, now, heavy ? 0.05 : 0.028);
}
