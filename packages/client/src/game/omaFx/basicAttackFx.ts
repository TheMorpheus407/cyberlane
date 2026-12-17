// OMA's basic attack (`docs/characters/oma.md`): a fencing thrust of the cane that leaves a dotted drafting trace
// and a brass click at the ferrule; at contact a caliper closes on the target and a dimension line measures the
// shot. Up close the cane comes down in a diagonal whack with one thin compass arc.
import { pushPeakingIn } from "../sudoFx/bodyMotion.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { STROKE } from "../sudoFx/strokeShader.ts";
import { aimOf, heldMark, line, mark, OMA_BRASS, OMA_CREAM, OMA_SKY } from "./draft.ts";
import { LINE, MARK } from "./shaders.ts";

/** The ferrule's click: a few brass sparks thrown back along the cane. */
function ferruleClick(kit: FxKit, now: number, x: number, h: number, z: number, ux: number, uy: number, count: number): void {
  for (let i = 0; i < kit.scaledCount(count); i++) {
    const side = (Math.random() - 0.5) * 2.4;
    const speed = 2.2 + Math.random() * 2.6;
    kit.sparks.emit(now, SparkKind.Streak, x, h, z, (ux * 0.5 + uy * side) * speed, 0.6 + Math.random() * 1.6, (uy * 0.5 - ux * side) * speed, i % 3 === 0 ? OMA_CREAM : OMA_BRASS, 0.07 + Math.random() * 0.05, 0.2 + Math.random() * 0.14, 1.9);
  }
}

/** While she draws the cane back, a spirit level hangs over its tip and the bubble swings. */
export function basicPrep(kit: FxKit, now: number, unitId: number, mx: number, mh: number, my: number, teamHex: number, progress: number): void {
  const p = Math.max(0, Math.min(1, progress));
  heldMark(kit, now, mx, mh + 0.55, my, 0.48, teamHex, MARK.level, 7000 + unitId, p, 0.9 + 0.3 * p);
  kit.lights.hold(now, 7000 + unitId, mx, mh, my, OMA_SKY, 1.8, 0.5 * p, 0.08, 1);
}

/** The thrust: a dotted trace ahead of the ferrule; the third of a run is drawn twice and clicks louder. */
export function basicRangedRelease(kit: FxKit, now: number, unitId: number, _ox: number, _oy: number, mx: number, mh: number, my: number, dx: number, dy: number, teamHex: number, comboStep: number): void {
  const { ux, uy, nx, ny } = aimOf(dx, dy);
  const finisher = comboStep % 3 === 2;
  // A thrust carries her forward a little; nothing kicks her back.
  kit.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: finisher ? 0.12 : 0.07, tilt: finisher ? 0.08 : 0.05, life: 0.24, attack: 0.2 });
  const reach = finisher ? 4.2 : 3.2;
  line(kit, now, 0.34, mx, my, mx + ux * reach, my + uy * reach, mh, 0.5, teamHex, LINE.dotted);
  if (finisher) {
    for (const side of [-1, 1]) {
      line(kit, now + 0.03, 0.3, mx + nx * 0.32 * side, my + ny * 0.32 * side, mx + nx * 0.32 * side + ux * reach * 0.7, my + ny * 0.32 * side + uy * reach * 0.7, mh, 0.4, teamHex, LINE.dotted, 0.9);
    }
  }
  mark(kit, now, finisher ? 0.3 : 0.24, mx, mh, my, finisher ? 0.85 : 0.65, teamHex, MARK.dial);
  ferruleClick(kit, now, mx, mh, my, -ux, -uy, finisher ? 9 : 5);
  kit.lights.burst(now, mx + ux * 0.4, mh, my + uy * 0.4, OMA_SKY, 2.0, finisher ? 1.4 : 1.0, 0.24, 0.015, 2);
}

/** Wind-up of the whack: she steps in so that she is furthest forward on the hit, `releaseIn` seconds from now. */
export function basicMeleeWindup(kit: FxKit, now: number, unitId: number, dx: number, dy: number, releaseIn: number): void {
  const { ux, uy } = aimOf(dx, dy);
  kit.motion.push(unitId, now, pushPeakingIn(releaseIn, 0.26, { dirX: ux, dirZ: uy, slide: 0.2, tilt: 0.14 }));
}

/** The whack: one thin arc from over her shoulder down across the target; the second of a pair comes back up. */
export function basicMeleeRelease(kit: FxKit, now: number, unitId: number, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number, stepped: boolean): void {
  const { ux, uy, nx, ny, yaw } = aimOf(dx, dy);
  const back = comboStep % 2 === 1;
  const side = back ? -1 : 1;
  if (!stepped) kit.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: 0.1, tilt: 0.08, life: 0.24, attack: 0.2 });
  const cx = ox + ux * 0.5 + nx * 0.12 * side;
  const cz = oy + uy * 0.5 + ny * 0.12 * side;
  kit.emit("arcLines", now, 0.3, cx, 1.15, cz, teamHex, OMA_SKY, {
    sx0: -side * 1.7,
    sy0: 1.0,
    sz0: 1.6,
    sx1: -side * 1.95,
    sz1: 1.85,
    rx: 0.5 * side,
    ry: yaw + Math.PI * 0.42 * side,
    rz: -0.7 * side,
    vry: -2.4 * side,
    p1: 5.4,
    p2: 1.0,
    p3: STROKE.slash,
    easePower: 3.0,
  });
  kit.lights.burst(now, ox + ux * 0.8, 1.0, oy + uy * 0.8, OMA_SKY, 2.2, 1.2, 0.3, 0.015, 2);
}

/**
 * Contact, on the server's hit: the caliper closes on the near side of the target, ruler ticks fly off it, and for
 * a thrust the dimension line from her to the target states the distance. Whacks and finishers hold a little longer.
 */
export function basicHit(kit: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, comboStep: number, melee: boolean, sx?: number, sy?: number): void {
  const heavy = melee || comboStep % 3 === 2;
  const { ux, uy } = aimOf(dx, dy);
  const px = tx - ux * 0.3;
  const pz = ty - uy * 0.3;
  const size = heavy ? 1.0 : 0.82;

  if (!melee && sx !== undefined && sy !== undefined && Math.hypot(px - sx, pz - sy) > 1.6) {
    line(kit, now, 0.32, sx + ux * 0.8, sy + uy * 0.8, px, pz, th - 0.02, 0.5, teamHex, LINE.dimension, 1.1);
  }
  mark(kit, now, heavy ? 0.36 : 0.3, px, th, pz, size, teamHex, MARK.caliper, 1.3);
  mark(kit, now, 0.26, tx, th, ty, size * 1.25, teamHex, MARK.dial, 1.0);
  ferruleClick(kit, now, px, th, pz, ux, uy, heavy ? 12 : 7);
  kit.sparks.starFlare(now, px, th, pz, OMA_CREAM, heavy ? 0.7 : 0.5, 0.1, 2.2);
  kit.sparks.embers(now, tx, ty, 0.8, OMA_SKY, OMA_CREAM, kit.scaledCount(heavy ? 5 : 3), 0.7, 0.5);

  kit.lights.burst(now, px, th, pz, teamHex, heavy ? 2.8 : 2.4, heavy ? 1.7 : 1.3, 0.3, 0.015, 4);
  kit.lights.burst(now, tx, 0.4, ty, OMA_SKY, 1.8, 0.9, 0.26, 0.015, 3);
  kit.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.22 : 0.11, tilt: heavy ? 0.18 : 0.09, life: heavy ? 0.3 : 0.22, attack: 0.2 });
  kit.triggerHitStop(targetId, now, heavy ? 0.05 : 0.028);
}
