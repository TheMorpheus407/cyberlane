// Contact of one of HALO's Programs on one target: sound rings facing the hit, a silver point, glints thrown
// past. The rings stay small enough that the struck figure and its bar read through them.
import type { FxKit } from "../sudoFx/fxKit.ts";
import { aimOf, glints, groundRings, HALO_COBALT, HALO_SILVER, standingRings } from "./draw.ts";

interface HitLook {
  /** Radius of the widest ring, metres. */
  reach: number;
  rings: number;
  life: number;
  glints: number;
  speed: number;
  light: number;
  /** Whether a ring also runs out on the ground under the target. */
  floor: boolean;
}

const LOOKS: Record<string, HitLook> = {
  ultimate: { reach: 1.0, rings: 3, life: 0.32, glints: 8, speed: 8.5, light: 1.1, floor: true },
  line: { reach: 1.35, rings: 4, life: 0.36, glints: 22, speed: 12, light: 1.9, floor: false },
  cone: { reach: 1.05, rings: 3, life: 0.32, glints: 10, speed: 9.5, light: 1.3, floor: false },
  circle: { reach: 0.95, rings: 3, life: 0.3, glints: 10, speed: 9, light: 1.3, floor: true },
  target: { reach: 1.1, rings: 3, life: 0.32, glints: 12, speed: 9.5, light: 1.4, floor: false },
};
const DEFAULT_LOOK: HitLook = { reach: 1.0, rings: 3, life: 0.3, glints: 10, speed: 9.5, light: 1.2, floor: false };

export function hitLookFor(shapeKind: string | undefined, ultimate: boolean): HitLook {
  return ultimate ? LOOKS.ultimate : (LOOKS[shapeKind ?? ""] ?? DEFAULT_LOOK);
}

export function programHit(kit: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, shapeKind: string | undefined, ultimate: boolean): void {
  const look = hitLookFor(shapeKind, ultimate);
  const { ux, uy, yaw } = aimOf(dx, dy);
  const px = tx - ux * 0.34;
  const pz = ty - uy * 0.34;
  standingRings(kit, now, look.life, px, th, pz, yaw, look.reach, teamHex, { count: look.rings, from: 0.22, gapAt: 0.9 });
  if (look.floor) groundRings(kit, now, look.life + 0.1, tx, ty, look.reach * 1.25, teamHex, { count: 2, from: 0.4, weight: 0.8 });
  kit.sparks.starFlare(now, px, th, pz, HALO_SILVER, look.reach * 0.9, 0.12, 2.3);
  glints(kit, now, tx, th, ty, teamHex, look.glints, look.speed, { x: ux, y: 0.28, z: uy, coneSpread: 0.85 }, 1.2);
  kit.lights.burst(now, px, th, pz, HALO_COBALT, 2.8, look.light, 0.34, 0.015, 4);
  kit.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: ultimate ? 0.16 : 0.22, tilt: ultimate ? 0.12 : 0.16, life: 0.28, attack: 0.2 });
  kit.triggerHitStop(targetId, now, ultimate ? 0.044 : 0.05);
}
