// HALO's ground-area Programs: the mic drop. A follow-spot finds the mark and narrows onto it; on the release the
// mark is struck: shock rings run to the edge of the area, and equaliser bars stand up on its rim, dance, and fall.
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { barRing, glints, groundRings, HALO_COBALT, HALO_SILVER, spot } from "./draw.ts";
import { RING } from "./shaders.ts";
import { BARS } from "./stageShaders.ts";

/** A mark within this distance of the dropped mic is struck where the mic lies, metres. */
const LANDING_REACH = 1.3;

/** Key press to release: the spot closes on the mark, a thin ring shows the area. */
export function dropAnticipation(kit: FxKit, now: number, c: CastShape): void {
  const R = Math.max(0.8, c.radius);
  spot(kit, now, c.windup + 0.3, c.ax, c.ay, R * 1.15, 6, c.teamHex, { radiusEnd: R * 0.5, hdr: 1.4 });
  groundRings(kit, now, c.windup + 0.1, c.ax, c.ay, R, c.teamHex, { mode: RING.closing, count: 2, weight: 0.7, hdr: 0.85 });
  kit.lights.burst(now, c.ax, 0.8, c.ay, HALO_COBALT, 2.4, 0.9, c.windup + 0.12, c.windup * 0.8, 2);
}

export function dropRelease(kit: FxKit, now: number, c: CastShape): void {
  const R = Math.max(0.8, c.radius);
  // He rises onto the drop and comes down with it.
  kit.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, lift: 0.22, tilt: 0.12, slide: 0.06, life: 0.38, attack: 0.3 });
  kit.kick(c.unitId, 0, 1, 5.5, 120);

  groundRings(kit, now, 0.6, c.ax, c.ay, R, c.teamHex, { count: 4, from: 0.3, gapAt: c.yaw + 0.8, pool: 1, hdr: 1.3, h: 0.1 });
  barRing(kit, now + 0.04, 0.95, c.ax, c.ay, R * 0.97, Math.min(2.2, 0.9 + R * 0.35), c.teamHex, { mode: BARS.beat, hdr: 1.2, yaw: c.yaw });
  // The strike itself is where the mic lands (`c.mx`, `c.my`: its head on the release) when the mark is that
  // near; a mark further off than the cable reaches is struck at the mark.
  const near = c.mh < 0.6 && Math.hypot(c.mx - c.ax, c.my - c.ay) < LANDING_REACH;
  const ix = near ? c.mx : c.ax;
  const iz = near ? c.my : c.ay;
  groundRings(kit, now, 0.3, ix, iz, 0.9, c.teamHex, { count: 2, from: 0.15, weight: 1.2, hdr: 1.4, h: 0.11 });
  kit.sparks.starFlare(now, ix, 0.3, iz, HALO_SILVER, 1.5, 0.14, 2.6);
  glints(kit, now, ix, 0.2, iz, c.teamHex, 22, 8.5, { x: 0, y: 1, z: 0, coneSpread: 1.3 }, 1.2);
  kit.sparks.embers(now, c.ax, c.ay, R * 0.8, c.teamHex, HALO_SILVER, kit.scaledCount(8), 0.9, 0.3);
  kit.lights.burst(now, c.ax, 0.7, c.ay, HALO_COBALT, Math.max(3, R * 1.3), 2.2, 0.5, 0.015, 4);
  kit.lights.burst(now + 0.1, c.ax, 0.4, c.ay, c.teamHex, Math.max(2.4, R), 1.0, 0.7, 0.05, 2);
}
