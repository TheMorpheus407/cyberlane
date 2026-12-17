// HALO's basic attack (`docs/characters/halo.md`, "In the match"). Ranged: the mic-pistol snaps out from the collar
// and its head leaves a harmonic ribbon (`micFx.ts`), a sound burst leaves the grille, a looping sine pulse flies
// to the target, and on the server's hit concentric rings open at the contact. Melee: he throws the mic on its
// coiled cable across his chest (the cable is drawn by `micFx.ts`); the crack is at the mic's head on the hit.
import { pushPeakingIn } from "../sudoFx/bodyMotion.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { aimOf, arc, glints, groundRings, HALO_COBALT, HALO_SILVER, standingRings, wave } from "./draw.ts";
import { micHeadNear, micHeadOf, notePrep, sawPrep, swingRibbon } from "./micFx.ts";
import { RING, WAVE } from "./shaders.ts";
import { ARC } from "./stageShaders.ts";

/** Height of his collar, where the draw starts, and of his extended arm; used when the mic itself is not known. */
const COLLAR_H = 1.5;
const ARM_H = 1.28;
/** Seconds the whip is in the air around the hit: the mic leaves the fist 0.12 s before it and swings on after. */
const WHIP_BEFORE = 0.12;
const WHIP_AFTER = 0.12;
/** The mic counts as thrown when its head is this far in front of him, metres. */
const MIC_OUT = 0.8;
/** Length of the pulse in flight, metres; the finisher's is longer and swings wider. */
const PULSE_LENGTH = 1.7;

/** Charge at the mic head while he draws: two rings closing on the grille, and the ribbon behind the draw. */
export function basicPrep(kit: FxKit, now: number, unitId: number, mx: number, mh: number, my: number, teamHex: number, progress: number): void {
  const p = Math.max(0, Math.min(1, progress));
  notePrep(unitId, now);
  swingRibbon(unitId, now, 0.1, 0.26);
  standingRings(kit, now, 0.09, mx, mh, my, 0, 0.34 - 0.1 * p, teamHex, { mode: RING.held, count: 2, hdr: 0.9 + 0.5 * p, weight: 0.8, tag: 1000 + unitId });
  kit.lights.hold(now, 1000 + unitId, mx, mh, my, HALO_COBALT, 2.0, 0.6 * p, 0.08, 1);
}

/** Ranged release, at the grille. Step 3, the finisher, is wider and stamps a ring on the stage. */
export function basicRangedRelease(kit: FxKit, now: number, unitId: number, ox: number, oy: number, mx: number, mh: number, my: number, dx: number, dy: number, teamHex: number, comboStep: number): void {
  const { ux, uy, yaw } = aimOf(dx, dy);
  const step = comboStep % 3;
  const finisher = step === 2;
  const side = step === 1 ? -1 : 1;
  kit.motion.push(unitId, now, { dirX: -ux, dirZ: -uy, slide: finisher ? 0.1 : 0.06, tilt: finisher ? 0.08 : 0.05, life: 0.2 });

  swingRibbon(unitId, now, 0.08, 0.26);
  // Another player's HALO: his draw was not seen, so the release stands in for it with one arc from the collar.
  if (!sawPrep(unitId, now)) arc(kit, now, 0.3, ox, (COLLAR_H + ARM_H) * 0.5, oy, yaw - side * 0.95, 0.95, teamHex, { side, mode: ARC.ribbon, turns: 3.5, bank: -0.22, swing: 0.5 });

  standingRings(kit, now, finisher ? 0.3 : 0.24, mx + ux * 0.12, mh, my + uy * 0.12, yaw, finisher ? 0.85 : 0.6, teamHex, { count: finisher ? 3 : 2, from: 0.3, gapAt: side * 1.2 });
  kit.sparks.starFlare(now, mx, mh, my, HALO_SILVER, finisher ? 0.7 : 0.5, 0.1, 2.0);
  glints(kit, now, mx, mh, my, teamHex, finisher ? 10 : 6, 5.5, { x: ux, y: 0.25, z: uy, coneSpread: 0.6 }, 0.8);
  if (finisher) groundRings(kit, now, 0.42, ox, oy, 1.5, teamHex, { count: 2, from: 0.35, weight: 0.8 });

  kit.lights.burst(now, mx, mh, my, HALO_COBALT, 2.4, finisher ? 1.5 : 1.1, 0.26, 0.015, 3);
  kit.lights.burst(now, ox + ux * 0.8, 0.5, oy + uy * 0.8, teamHex, 1.9, 0.8, 0.3, 0.02, 2);
}

/**
 * The shot in flight, every frame, at its head: a short packet of his sine wave with its overtone, looping as it
 * flies, and one small ring riding on its head. The build's bolt is not drawn for him.
 */
export function basicShotFrame(kit: FxKit, now: number, shotId: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number, comboStep: number): void {
  const finisher = comboStep % 3 === 2;
  const length = finisher ? PULSE_LENGTH * 1.35 : PULSE_LENGTH;
  const tag = 20000 + (shotId % 4000) * 2;
  wave(kit, now, 0.07, x - ux * length, h, y - uy * length, Math.atan2(ux, uy), length, finisher ? 0.62 : 0.46, teamHex, { mode: WAVE.held, perMetre: 1.3, amp: 0.85, hdr: finisher ? 1.4 : 1.2, tag });
  standingRings(kit, now, 0.07, x, h, y, Math.atan2(ux, uy), finisher ? 0.34 : 0.26, teamHex, { mode: RING.held, count: 1, weight: 0.9, hdr: 1.2, tag: tag + 1 });
  kit.lights.hold(now, tag, x, h, y, HALO_COBALT, 2.0, finisher ? 1.2 : 0.9, 0.08, 2);
}

/** Wind-up of the whip: he steps in so that he is furthest forward on the hit, `releaseIn` seconds from now. */
export function basicMeleeWindup(kit: FxKit, now: number, unitId: number, dx: number, dy: number, releaseIn: number): void {
  const { ux, uy } = aimOf(dx, dy);
  kit.motion.push(unitId, now, pushPeakingIn(releaseIn, 0.22, { dirX: ux, dirZ: uy, slide: 0.24, tilt: 0.12 }));
  swingRibbon(unitId, now + Math.max(0, releaseIn - WHIP_BEFORE), WHIP_BEFORE + WHIP_AFTER, 0.34);
}

/** Melee release, on the hit: the crack at the mic's head, which is as far out as the cable lets it go. */
export function basicMeleeRelease(kit: FxKit, now: number, unitId: number, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number, stepped: boolean): void {
  const { ux, uy, nx, ny, yaw } = aimOf(dx, dy);
  const backhand = comboStep % 2 === 1;
  if (!stepped) kit.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: 0.1, tilt: 0.08, life: 0.24, attack: 0.2 });
  swingRibbon(unitId, now, WHIP_AFTER, 0.34);

  const head = micHeadOf(unitId, now);
  // A release that arrives while the mic is still coiling has no crack yet: that is drawn on the hit (`basicHit`).
  if (head && (head.x - ox) * ux + (head.z - oy) * uy < MIC_OUT) {
    kit.lights.burst(now, ox + ux * 1.2, 1.1, oy + uy * 1.2, HALO_COBALT, 2.5, 1.2, 0.34, 0.06, 3);
    return;
  }
  const tipX = head ? head.x : ox + ux * 1.4;
  const tipH = head ? head.y : ARM_H;
  const tipZ = head ? head.z : oy + uy * 1.4;
  const side = backhand ? 1 : -1;
  standingRings(kit, now, 0.22, tipX, tipH, tipZ, yaw, 0.5, teamHex, { count: 2, from: 0.25, weight: 0.8, gapAt: side });
  kit.sparks.starFlare(now, tipX, tipH, tipZ, HALO_SILVER, 0.55, 0.1, 2.1);
  glints(kit, now, tipX, tipH, tipZ, teamHex, 7, 6.5, { x: ux * 0.5 + nx * side, y: 0.3, z: uy * 0.5 + ny * side, coneSpread: 0.6 }, 0.8);
  kit.lights.burst(now, tipX, tipH, tipZ, HALO_COBALT, 2.5, 1.4, 0.34, 0.015, 3);
}

/**
 * Contact, on the server's hit: concentric rings, a silver point, glints thrown past the target. A melee hit is
 * drawn where the mic's head is, if it is at the target; finishers and melee hits stop the target longer.
 */
export function basicHit(kit: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, comboStep: number, melee: boolean, sx?: number, sy?: number): void {
  const heavy = melee || comboStep % 3 === 2;
  const scale = heavy ? 1.2 : 1.0;
  const { ux, uy, yaw } = aimOf(dx, dy);
  let px = tx - ux * 0.34;
  let ph = th;
  let pz = ty - uy * 0.34;
  if (melee && sx !== undefined && sy !== undefined) {
    const head = micHeadNear(sx, sy, now);
    if (head && Math.hypot(head.x - tx, head.z - ty) < 1.1) {
      px = head.x;
      ph = Math.max(0.5, head.y);
      pz = head.z;
    }
  }

  standingRings(kit, now, heavy ? 0.36 : 0.3, px, ph, pz, yaw, (melee ? 0.8 : 0.95) * scale, teamHex, { count: heavy ? 4 : 3, from: 0.22, gapAt: comboStep % 2 === 0 ? 0.9 : -0.9 });
  kit.sparks.starFlare(now, px, ph, pz, HALO_SILVER, (melee ? 0.9 : 1.1) * scale, heavy ? 0.13 : 0.11, 2.3);
  glints(kit, now, tx, th, ty, teamHex, heavy ? 20 : 13, heavy ? 9.5 : 8.0, { x: ux, y: 0.28, z: uy, coneSpread: 0.8 }, scale * 1.2);
  if (heavy) groundRings(kit, now, 0.4, tx, ty, 1.25, teamHex, { count: 2, from: 0.4, weight: 0.8 });
  kit.sparks.embers(now, tx, ty, 1.0, teamHex, HALO_SILVER, kit.scaledCount(heavy ? 5 : 3), 0.7, 0.4);

  kit.lights.burst(now, px, ph, pz, HALO_COBALT, heavy ? 3.0 : 2.6, heavy ? 1.9 : 1.6, 0.34, 0.015, 4);
  kit.lights.burst(now, tx + ux * 0.6, 0.42, ty + uy * 0.6, teamHex, 1.8, 1.0, 0.28, 0.015, 3);

  kit.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.24 : 0.12, tilt: heavy ? 0.18 : 0.09, life: heavy ? 0.3 : 0.22, attack: 0.2 });
  kit.triggerHitStop(targetId, now, heavy ? 0.05 : 0.028);
}
