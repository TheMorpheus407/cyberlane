// HALO's line Programs: the spotlight stage lunge. A follow-spot finds him while a faint wave line shows the
// lane of the shot; on the release the lane rings out as one long sound wave with rings threaded on it, and a
// shot in flight carries a ring of its own.
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { glints, HALO_COBALT, HALO_SILVER, spot, standingRings, wave } from "./draw.ts";
import { RING, WAVE } from "./shaders.ts";

const SHOT_H = 1.12;

function laneLength(c: CastShape): number {
  return Math.max(3, c.length > 0.2 ? c.length : Math.hypot(c.ax - c.ox, c.ay - c.oy));
}

/** Key press to release: the spot comes down on him and the lane hums. */
export function lineAnticipation(kit: FxKit, now: number, c: CastShape): void {
  const life = c.windup + 0.14;
  kit.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.05, tilt: 0.08, life: c.windup + 0.08, attack: 0.85 });
  spot(kit, now, life + 0.2, c.ox, c.oy, 1.25, 5.2, c.teamHex, { radiusEnd: 0.85, hdr: 1.4 });
  wave(kit, now, life, c.mx, SHOT_H, c.my, c.yaw, laneLength(c) - 0.6, Math.max(0.5, c.width * 0.9), c.teamHex, { mode: WAVE.held, perMetre: 0.9, amp: 0.3, overtone: 0, hdr: 0.75 });
}

/** The release: the lunge, and the whole lane as one plucked wave with three rings opening along it in turn. */
export function lineRelease(kit: FxKit, now: number, c: CastShape): void {
  const length = laneLength(c);
  kit.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, slide: 0.26, tilt: 0.2, life: 0.38, attack: 0.2 });
  kit.kick(c.unitId, c.ux, c.uy, 5, 110);
  wave(kit, now, 0.42, c.mx, SHOT_H, c.my, c.yaw, length - 0.5, Math.max(1.0, c.width * 1.5), c.teamHex, { mode: WAVE.pluck, perMetre: 0.55, hdr: 1.35 });
  [0.22, 0.5, 0.78].forEach((share, i) => {
    const d = length * share;
    standingRings(kit, now + i * 0.05, 0.34, c.ox + c.ux * d, SHOT_H, c.oy + c.uy * d, c.yaw, 1.05 - i * 0.14, c.teamHex, { count: 2, from: 0.3, gapAt: i === 1 ? 1.4 : -0.8 });
  });
  kit.sparks.starFlare(now, c.mx, c.mh, c.my, HALO_SILVER, 1.1, 0.12, 2.4);
  glints(kit, now, c.mx, c.mh, c.my, c.teamHex, 14, 9, { x: c.ux, y: 0.2, z: c.uy, coneSpread: 0.45 });
  kit.lights.burst(now, c.ox + c.ux * 1.4, 1.1, c.oy + c.uy * 1.4, HALO_COBALT, 2.8, 1.7, 0.32, 0.015, 3);
  kit.lights.burst(now + 0.06, c.ox + c.ux * length * 0.6, 0.9, c.oy + c.uy * length * 0.6, c.teamHex, 2.4, 1.2, 0.3, 0.02, 2);
}

/** A shot in flight, called every frame it is visible: its wave back to where it was first seen, a ring at its head. */
export function shotFlight(kit: FxKit, now: number, id: number, sx: number, sy: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number, shed: boolean): void {
  const length = Math.min(4.5, Math.max(0.4, Math.hypot(x - sx, y - sy) + 0.3));
  const yaw = Math.atan2(ux, uy);
  wave(kit, now, 0.1, x - ux * length, h, y - uy * length, yaw, length, 0.7, teamHex, { mode: WAVE.held, perMetre: 1.0, amp: 0.7, hdr: 1.2, tag: 2000 + id });
  standingRings(kit, now, 0.1, x, h, y, yaw, 0.5, teamHex, { mode: RING.held, count: 2, weight: 0.9, tag: 2200 + id });
  kit.lights.hold(now, 2000 + id, x, h, y, HALO_COBALT, 2.4, 1.4, 0.09, 2);
  if (shed) glints(kit, now, x - ux * 0.4, h, y - uy * 0.4, teamHex, 1, 2.5, { x: -ux, y: 0.3, z: -uy, coneSpread: 0.9 }, 0.7);
}
