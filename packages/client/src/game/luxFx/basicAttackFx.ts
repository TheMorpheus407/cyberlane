// LUX's basic attack (`docs/characters/lux.md`, "In the match"). Ranged: the Applicator whips through an S-curve
// into a point, a ring frames the dart at its tip, PIP strobes on her shoulder. Melee: one wide backhand sweep
// across her front. Contact: a ring, the sparkle, glitter; a finisher leaves the GLOSS lip print.
import { pushPeakingIn } from "../sudoFx/bodyMotion.ts";
import { GLYPH } from "./glyphShader.ts";
import type { LuxKit } from "./draw.ts";
import { aimOf, onSocket } from "./draw.ts";
import { glitter, pipFlash, ringPop, sparkle } from "./marks.ts";
import { LUX_CHAMPAGNE, LUX_PEARL } from "./palette.ts";
import { RIBBON } from "./ribbonShader.ts";

/** The third ranged shot and every second melee hit are the heavy ones. */
export function isFinisher(comboStep: number, melee: boolean): boolean {
  return melee ? comboStep % 2 === 1 : comboStep % 3 === 2;
}

/**
 * Ranged release. `mx`, `mh`, `my` is the Applicator's tip, `px`, `ph`, `pz` PIP's lens, both at this instant;
 * the ring and the shutter then ride their sockets.
 */
export function basicRangedRelease(
  kit: LuxKit,
  now: number,
  unitId: number,
  mx: number,
  mh: number,
  my: number,
  px: number,
  ph: number,
  pz: number,
  dx: number,
  dy: number,
  teamHex: number,
  comboStep: number,
): void {
  const { ux, uy, nx, ny, yaw } = aimOf(dx, dy);
  const finisher = isFinisher(comboStep, false);
  const side = comboStep % 3 === 1 ? -1 : 1;
  // The hip pops against the shot.
  kit.motion.push(unitId, now, { dirX: -ux + nx * 0.5 * side, dirZ: -uy + ny * 0.5 * side, slide: finisher ? 0.09 : 0.05, tilt: finisher ? 0.08 : 0.05, life: 0.2 });

  kit.emit("glyphs", now, finisher ? 0.3 : 0.24, 0, 0, 0, teamHex, LUX_CHAMPAGNE, {
    ...onSocket(unitId, "applicator", mx, mh, my),
    billboard: true,
    sx0: 0.14,
    sx1: finisher ? 0.6 : 0.44,
    p1: GLYPH.ring,
    p2: 1.6,
    ex1: 1.5,
    easePower: 3.4,
  });

  // The S-curve leaves the tip toward the target; each step of the combo bends the other way.
  const length = finisher ? 3.1 : 2.3;
  kit.emit("ribbons", now, finisher ? 0.42 : 0.36, mx, mh, my, teamHex, LUX_CHAMPAGNE, {
    sx0: side * length * 1.1,
    sy0: length,
    sz0: length * 0.85,
    sx1: side * length * 1.25,
    sz1: length,
    ry: yaw,
    p1: 0.3,
    p2: 1.25,
    p3: RIBBON.gloss,
    easePower: 3,
  });
  kit.trail(now, { unitId, socket: "applicator", variant: RIBBON.gloss, halfWidth: 0.06, record: 0.14, fade: 0.2, window: 0.3, teamHex, accentHex: LUX_CHAMPAGNE, intensity: 1.2 });

  sparkle(kit, now, mx, mh, my, finisher ? 0.7 : 0.5, 0.12);
  pipFlash(kit, now, unitId, px, ph, pz, teamHex, finisher);
  glitter(kit, now, mx, mh, my, ux, 0.25, uy, finisher ? 8 : 5, 5.5, 0.5);
  kit.lights.burst(now, mx + ux * 0.4, mh, my + uy * 0.4, LUX_PEARL, 1.8, finisher ? 0.9 : 0.65, 0.22, 0.015, 3);
}

/**
 * One frame of the ranged wind-up, `progress` 0 to 1 toward the release: a ring of light gathers onto the
 * Applicator's tip. (PIP's ring light comes up with it; the manager draws that with her standing LED.)
 */
export function basicRangedWindup(kit: LuxKit, now: number, unitId: number, mx: number, mh: number, my: number, teamHex: number, progress: number): void {
  kit.emit("glyphs", now, 0.08, 0, 0, 0, teamHex, LUX_CHAMPAGNE, {
    ...onSocket(unitId, "applicator", mx, mh, my),
    billboard: true,
    sx0: 0.42 - 0.28 * progress,
    p1: GLYPH.ring,
    p2: 0.9 + 0.9 * progress,
    p3: 1,
    ex1: 1.2 + 0.8 * progress,
    ex3: 1,
    tag: 7700 + unitId,
  });
  kit.lights.hold(now, 1000 + unitId, mx, mh, my, LUX_PEARL, 1.6, 0.5 * progress, 0.08, 1);
}

/** Tag of the standing, undrawn record of where a unit's Applicator tip has been (`SocketTrailSpec.hidden`). */
export function tipRecordTag(unitId: number): number {
  return 7600 + unitId;
}

/** Seconds before the hit at which her hand leaves her far side for the sweep; the stroke shows the swing from there. */
export const SWING_BEFORE_HIT = 0.14;
/** Seconds after the hit until her hand has come to rest on the other side. */
const SWING_AFTER_HIT = 0.08;

/** Wind-up of the sweep: she steps in so that she is furthest forward on the hit. */
export function basicMeleeWindup(kit: LuxKit, now: number, unitId: number, dx: number, dy: number, releaseIn: number): void {
  const { ux, uy } = aimOf(dx, dy);
  kit.motion.push(unitId, now, pushPeakingIn(releaseIn, 0.24, { dirX: ux, dirZ: uy, slide: 0.22, tilt: 0.12 }));
}

/**
 * The backhand sweep, drawn on the path the Applicator's tip really takes: a lacquered band and a sheer band of
 * light just outside it. Asked for `hitIn` seconds before the hit (0: on the hit, for another player's LUX,
 * whose wind-up the client does not see), it takes up what the tip has travelled since the swing began and
 * follows the hand until it comes to rest.
 */
export function meleeStroke(kit: LuxKit, now: number, unitId: number, hitIn: number): void {
  const takeUp = { tag: tipRecordTag(unitId), since: now + hitIn - SWING_BEFORE_HIT };
  const record = hitIn + SWING_AFTER_HIT;
  kit.trail(now, { unitId, socket: "applicator", variant: RIBBON.gloss, halfWidth: 0.19, record, fade: 0.22, window: 0.5, teamHex: LUX_PEARL, accentHex: LUX_CHAMPAGNE, intensity: 1.25, takeUp });
  kit.trail(now, { unitId, socket: "applicator", variant: RIBBON.light, halfWidth: 0.3, record, fade: 0.3, window: 0.5, teamHex: LUX_PEARL, accentHex: LUX_CHAMPAGNE, intensity: 1.0, takeUp });
}

/** Melee release, on the hit: glitter off the stroke, and the sparkle where her hand comes to rest. */
export function basicMeleeRelease(kit: LuxKit, now: number, unitId: number, ox: number, oy: number, dx: number, dy: number, comboStep: number, stepped: boolean): void {
  const { ux, uy } = aimOf(dx, dy);
  const second = isFinisher(comboStep, true);
  // Without a wind-up seen (another player's LUX) the step can only follow the sweep, so it stays small.
  if (!stepped) kit.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: 0.1, tilt: 0.08, life: 0.24, attack: 0.2 });

  const hand = kit.socketPoint(unitId, "applicator", ox + ux * 0.9, oy + uy * 0.9);
  glitter(kit, now, hand.x, hand.y, hand.z, ux, 0.25, uy, 6, 4.5, 0.7);
  kit.lights.burst(now, hand.x, hand.y, hand.z, LUX_PEARL, 2.2, 0.8, 0.3, 0.015, 3);
  kit.schedule(now + SWING_AFTER_HIT, (at) => {
    const rest = kit.socketPoint(unitId, "applicator", ox + ux * 0.9, oy + uy * 0.9);
    sparkle(kit, at, rest.x, rest.y, rest.z, second ? 0.7 : 0.5);
  });
}


/**
 * Contact, on the server's hit: the ring opens on the near side of the target, the sparkle sits in it, glitter is
 * thrown past. A finisher stamps the lip print above the target and holds it for a hit-stop.
 */
export function basicHit(kit: LuxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, comboStep: number, melee: boolean): void {
  const { ux, uy } = aimOf(dx, dy);
  const heavy = melee || isFinisher(comboStep, false);
  const px = tx - ux * 0.3;
  const pz = ty - uy * 0.3;

  ringPop(kit, now, px, th, pz, teamHex, 0.18, heavy ? 0.85 : 0.6, heavy ? 0.3 : 0.24);
  sparkle(kit, now, px, th, pz, heavy ? 1.1 : 0.8);
  glitter(kit, now, tx, th, ty, ux, 0.3, uy, heavy ? 14 : 8, heavy ? 8.5 : 7, 0.75);
  if (isFinisher(comboStep, melee)) {
    kit.emit("glyphs", now, 0.55, tx + ux * 0.1, th + 0.55, ty + uy * 0.1, teamHex, LUX_CHAMPAGNE, {
      billboard: true,
      vy: 0.3,
      sx0: 0.5,
      sx1: 0.36,
      rz: -0.22,
      p1: GLYPH.lips,
      p2: 1.4,
      easePower: 4,
    });
  }
  kit.lights.burst(now, px, th, pz, LUX_PEARL, heavy ? 2.6 : 2.2, heavy ? 1.1 : 0.8, 0.28, 0.015, 4);
  kit.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.22 : 0.11, tilt: heavy ? 0.18 : 0.09, life: heavy ? 0.3 : 0.22, attack: 0.2 });
  kit.triggerHitStop(targetId, now, heavy ? 0.048 : 0.028);
}
