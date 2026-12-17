// VOLTY's basic attack. Ranged: the can fizzes while he squashes down, snaps its tab on the release and throws a
// jagged bolt; where it lands, a comic pop. Up close: the belly-bump is a round shock on the road and the bonk a
// star over the target's head. His clips carry the body (hop, lunge, kickback), so nothing here moves him.
import type { FxKit } from "../sudoFx/fxKit.ts";
import { aimOf, bolt, fizz, heldMark, mark, sheet, VOLTY_SPARK, VOLTY_WHITE, zap } from "./fizz.ts";
import { BOLT, MARK, SHEET } from "./shaders.ts";

/** Tags of held meshes and lights, by unit. */
const PREP_TAG = 7000;

/** Charge in the can's mouth while he winds up: the bolt sticker swelling, fizz leaking out. */
export function basicPrep(kit: FxKit, now: number, unitId: number, mx: number, mh: number, my: number, teamHex: number, progress: number): void {
  const p = Math.max(0, Math.min(1, progress));
  heldMark(kit, now, mx, mh + 0.06, my, 0.16 + 0.14 * p, teamHex, MARK.bolt, PREP_TAG + unitId, 0.9 + 0.5 * p);
  if (Math.random() < 0.35 + 0.4 * p) fizz(kit, now, mx, mh, my, 0.12, 1, teamHex, 1.2);
  kit.lights.hold(now, PREP_TAG + unitId, mx, mh, my, VOLTY_SPARK, 2.0, 0.6 * p, 0.08, 1);
}

/** Ranged release: tab-snap at the muzzle, a short bolt down the line, bubbles. The finisher is bigger and forks. */
export function basicRangedRelease(kit: FxKit, now: number, _unitId: number, _ox: number, _oy: number, mx: number, mh: number, my: number, dx: number, dy: number, teamHex: number, comboStep: number): void {
  const { ux, uy, nx, ny } = aimOf(dx, dy);
  const finisher = comboStep % 3 === 2;
  const reach = finisher ? 2.6 : 1.9;
  mark(kit, now, 0.2, mx + ux * 0.12, mh, my + uy * 0.12, finisher ? 0.62 : 0.46, teamHex, MARK.pop, { grow: 1.5 });
  mark(kit, now, 0.42, mx, mh + 0.1, my, 0.17, teamHex, MARK.tab, { vx: -ux * 1.6 + nx * 1.2, vy: 2.6, vz: -uy * 1.6 + ny * 1.2 });
  bolt(kit, now, 0.16, mx, my, mx + ux * reach, my + uy * reach, mh, finisher ? 0.9 : 0.66, teamHex, BOLT.lightning, true);
  if (finisher) {
    for (const side of [-1, 1]) {
      bolt(kit, now, 0.14, mx, my, mx + ux * 1.6 + nx * 0.7 * side, my + uy * 1.6 + ny * 0.7 * side, mh, 0.5, teamHex, BOLT.lightning, true, 1.0);
    }
  }
  mark(kit, now, 0.5, mx + ux * 0.2, mh + 0.15, my + uy * 0.2, 0.42, teamHex, MARK.bubbles, { vy: 0.7, seed: comboStep + 1 });
  fizz(kit, now, mx, mh, my, 0.2, finisher ? 9 : 6, teamHex);
  kit.sparks.starFlare(now, mx, mh, my, VOLTY_WHITE, finisher ? 0.7 : 0.5, 0.1, 2.0);
  kit.lights.burst(now, mx + ux * 0.5, mh, my + uy * 0.5, VOLTY_SPARK, 2.6, finisher ? 1.8 : 1.4, 0.26, 0.015, 3);
  kit.lights.burst(now, mx, 0.4, my, teamHex, 1.8, 0.8, 0.3, 0.02, 2);
}

/** His clips lunge by themselves, timed to the hit; the wind-up draws nothing. */
export function basicMeleeWindup(_kit: FxKit, _now: number, _unitId: number, _dx: number, _dy: number, _releaseIn: number): void {}

/** Melee release. Step 1, the belly-bump: a round shock on the road in front of him. Step 2, the bonk: the can's arc. */
export function basicMeleeRelease(kit: FxKit, now: number, _unitId: number, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number, _stepped: boolean): void {
  const { ux, uy, nx, ny, yaw } = aimOf(dx, dy);
  const bonk = comboStep % 2 === 1;
  const cx = ox + ux * 0.95;
  const cz = oy + uy * 0.95;
  if (bonk) {
    // The can comes over the top from his right shoulder: two short bolts that cross above the target.
    bolt(kit, now, 0.2, ox - nx * 0.35, oy - ny * 0.35, cx, cz, 1.55, 0.6, teamHex, BOLT.lightning, true);
    mark(kit, now, 0.22, cx, 1.75, cz, 0.5, teamHex, MARK.pop, { grow: 1.35 });
  } else {
    sheet(kit, now, 0.36, cx - ux * 0.25, cz - uy * 0.25, 1.25, teamHex, SHEET.shock, { yaw });
    mark(kit, now, 0.2, cx - ux * 0.2, 0.75, cz - uy * 0.2, 0.55, teamHex, MARK.pop, { grow: 1.5 });
  }
  fizz(kit, now, cx, bonk ? 1.5 : 0.7, cz, 0.3, 5, teamHex);
  kit.lights.burst(now, cx, bonk ? 1.5 : 0.7, cz, teamHex, 2.6, 1.5, 0.34, 0.015, 3);
}

/**
 * Contact, on the server's hit: the pop on the near side of the target, jagged sparks thrown past it, and for a
 * shot the bolt from his can. Finishers and melee hits are heavier and hold the target for a moment.
 */
export function basicHit(kit: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, comboStep: number, melee: boolean, sx?: number, sy?: number): void {
  const heavy = melee || comboStep % 3 === 2;
  const scale = heavy ? 1.25 : 1.0;
  const { ux, uy } = aimOf(dx, dy);
  const px = tx - ux * 0.32;
  const pz = ty - uy * 0.32;

  if (!melee && sx !== undefined && sy !== undefined) {
    const dist = Math.hypot(px - sx, pz - sy);
    if (dist > 1.4) {
      const lx = (px - sx) / dist;
      const lz = (pz - sy) / dist;
      bolt(kit, now, heavy ? 0.2 : 0.16, sx + lx * 0.8, sy + lz * 0.8, px, pz, th, heavy ? 0.8 : 0.6, teamHex, BOLT.lightning);
    }
  }
  mark(kit, now, heavy ? 0.3 : 0.24, px, th + 0.05, pz, 0.5 * scale, teamHex, MARK.pop, { grow: 1.7 });
  mark(kit, now, 0.55, tx, th + 0.35, ty, 0.4 * scale, teamHex, MARK.bubbles, { vy: 0.9, seed: targetId + comboStep });
  if (heavy) sheet(kit, now, 0.34, tx, ty, 1.15 * scale, teamHex, SHEET.shock);
  kit.sparks.starFlare(now, px, th, pz, VOLTY_WHITE, (melee ? 1.0 : 1.3) * scale, heavy ? 0.14 : 0.11, 2.3);
  zap(kit, now, tx, th, ty, ux, uy, heavy ? 22 : 14, teamHex, heavy ? 10 : 8.5);

  kit.lights.burst(now, px, th, pz, VOLTY_SPARK, heavy ? 3.2 : 2.7, heavy ? 2.0 : 1.6, 0.34, 0.015, 4);
  kit.lights.burst(now, tx + ux * 0.6, 0.42, ty + uy * 0.6, teamHex, 1.8, 1.0, 0.28, 0.015, 3);

  kit.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.28 : 0.13, lift: melee ? 0.08 : 0, tilt: heavy ? 0.2 : 0.1, life: heavy ? 0.32 : 0.22, attack: 0.2 });
  kit.triggerHitStop(targetId, now, heavy ? 0.05 : 0.028);
}
