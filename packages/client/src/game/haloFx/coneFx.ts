// HALO's cone Programs: the conductor's sweep. His arm draws one wide harmonic ribbon across the front, and the
// sound leaves as wave fronts that fill exactly the cone the rules hit.
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { glints, groundRings, HALO_COBALT, HALO_SILVER } from "./draw.ts";
import { RING } from "./shaders.ts";

function spanOf(c: CastShape): number {
  return (Math.max(20, Math.min(170, c.angleDeg)) * Math.PI) / 180;
}

/** Key press to release: the first front stands at the cone's rim as a thin line, so the area reads at once. */
export function coneAnticipation(kit: FxKit, now: number, c: CastShape): void {
  const R = Math.max(1.5, c.radius);
  kit.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.05, tilt: 0.06, life: c.windup + 0.08, attack: 0.85 });
  groundRings(kit, now, c.windup + 0.12, c.ox, c.oy, R, c.teamHex, { mode: RING.fronts, count: 1, from: 0.96, span: spanOf(c), yaw: c.yaw, weight: 0.7, hdr: 0.8 });
  kit.lights.burst(now, c.mx, c.mh, c.my, HALO_COBALT, 2.2, 0.9, c.windup + 0.1, c.windup * 0.8, 2);
}

/** The release: the sweep of his arm, then four fronts running out to the rim. */
export function coneRelease(kit: FxKit, now: number, c: CastShape): void {
  const R = Math.max(1.5, c.radius);
  const span = spanOf(c);
  kit.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, slide: 0.12, tilt: 0.12, life: 0.34, attack: 0.25 });
  kit.kick(c.unitId, c.ux, c.uy, 4.5, 110);
  groundRings(kit, now, 0.62, c.ox, c.oy, R, c.teamHex, { mode: RING.fronts, count: 4, from: 0.5, span, yaw: c.yaw, gapAt: 0.3, pool: 0.5, hdr: 1.25, h: 0.12 });
  // The fronts also stand in the air at chest height, fainter: the sound is a wall, not a floor marking.
  groundRings(kit, now + 0.03, 0.5, c.ox, c.oy, R * 0.94, c.teamHex, { mode: RING.fronts, count: 2, from: 0.5, span: span * 0.9, yaw: c.yaw, weight: 0.7, hdr: 0.9, h: 1.1 });
  kit.sparks.starFlare(now, c.mx, c.mh, c.my, HALO_SILVER, 0.9, 0.12, 2.2);
  for (let i = 0; i < 5; i++) {
    const a = c.yaw + (i / 4 - 0.5) * span * 0.9;
    glints(kit, now, c.ox + Math.sin(a) * 1.2, 1.1, c.oy + Math.cos(a) * 1.2, c.teamHex, 4, 8, { x: Math.sin(a), y: 0.2, z: Math.cos(a), coneSpread: 0.4 }, 0.9);
  }
  kit.lights.burst(now, c.ox + c.ux * R * 0.45, 1.0, c.oy + c.uy * R * 0.45, HALO_COBALT, Math.max(2.6, R * 0.7), 1.6, 0.4, 0.02, 3);
}
