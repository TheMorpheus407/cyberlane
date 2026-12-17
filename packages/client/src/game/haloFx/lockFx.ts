// HALO's targeted Programs: the idol lock. The follow-spot swings onto the target, a focus ring closes on it and
// a bracket sets itself at a tilt (his head is tilted, so is his frame); on the release the line from mic to target
// rings out and the ring snaps shut.
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { aimOf, glints, groundRings, HALO_COBALT, HALO_SILVER, spot, standingRings, wave } from "./draw.ts";
import { RING, WAVE } from "./shaders.ts";

/** The tilt of the lock's frame, radians. */
export const LOCK_TILT = 0.21;
const TARGET_H = 1.15;

export function lockAnticipation(kit: FxKit, now: number, c: CastShape): void {
  const life = c.windup + 0.25;
  spot(kit, now, life, c.ax, c.ay, 1.5, 5.6, c.teamHex, { radiusEnd: 0.8, hdr: 1.4 });
  groundRings(kit, now, c.windup + 0.08, c.ax, c.ay, 1.5, c.teamHex, { mode: RING.closing, count: 3, weight: 0.8, gapAt: c.yaw });
  kit.emit("cornerBrackets", now, life, c.ax, TARGET_H, c.ay, c.teamHex, HALO_COBALT, {
    sx0: 1.25,
    sy0: 1.25,
    sz0: 1,
    sx1: 0.82,
    sy1: 0.82,
    rx: -0.5,
    rz: LOCK_TILT,
    p1: 0,
    p2: 1.05,
    easePower: 3,
  });
  kit.lights.burst(now, c.ax, 1.0, c.ay, HALO_COBALT, 2.2, 1.0, life, c.windup * 0.8, 2);
}

export function lockRelease(kit: FxKit, now: number, c: CastShape): void {
  const dist = Math.hypot(c.ax - c.mx, c.ay - c.my);
  const line = aimOf(c.ax - c.mx, c.ay - c.my);
  kit.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.08, tilt: 0.06, life: 0.26 });
  kit.kick(c.unitId, c.ux, c.uy, 4.2, 100);
  if (dist > 1.2) wave(kit, now, 0.34, c.mx, c.mh, c.my, line.yaw, dist - 0.4, 0.6, c.teamHex, { mode: WAVE.pluck, perMetre: 0.8, hdr: 1.3 });
  standingRings(kit, now, 0.34, c.ax - line.ux * 0.3, TARGET_H, c.ay - line.uy * 0.3, line.yaw, 1.1, c.teamHex, { count: 3, from: 0.2, gapAt: 1.1 });
  groundRings(kit, now, 0.4, c.ax, c.ay, 1.3, c.teamHex, { count: 2, from: 0.5, pool: 0.8 });
  kit.sparks.starFlare(now, c.ax, TARGET_H, c.ay, HALO_SILVER, 1.2, 0.12, 2.4);
  glints(kit, now, c.ax, TARGET_H, c.ay, c.teamHex, 14, 8, { x: line.ux, y: 0.3, z: line.uy, coneSpread: 0.9 });
  kit.lights.burst(now, c.ax, TARGET_H, c.ay, HALO_COBALT, 2.8, 1.8, 0.34, 0.015, 4);
}
