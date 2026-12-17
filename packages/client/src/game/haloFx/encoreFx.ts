// HALO's self casts and his ultimate: the concert encore. Follow-spots swing in from the four corners of the
// stage and cross above him; on the release a ring of equaliser bars stands at the exact radius of the effect,
// sound rings run out to it, and the spots swing back out. A plain self cast is the same picture in small.
// The spots stand behind and beside him (never between him and the camera), so the fight inside stays readable.
import type { FxKit } from "../sudoFx/fxKit.ts";
import { barRing, glints, groundRings, HALO_COBALT, HALO_SILVER, spot } from "./draw.ts";
import { RING } from "./shaders.ts";
import { BARS } from "./stageShaders.ts";

/** Where the lamps stand around him: `[x, z, leanX, leanZ]` per metre of stand-off; none in front (toward +Z). */
const LAMPS: readonly (readonly [number, number, number, number])[] = [
  [-1, -0.75, -0.2, -0.3],
  [1, -0.75, -0.2, 0.3],
  [-0.55, -1.15, -0.32, -0.16],
  [0.55, -1.15, -0.32, 0.16],
];

/** From the key press to the release: the spots swing in and cross over his head, the first ring closes on him. */
export function encoreAnticipation(kit: FxKit, now: number, unitId: number, ox: number, oy: number, teamHex: number, windup: number, ultimate: boolean): void {
  const lamps = ultimate ? LAMPS : LAMPS.slice(0, 2);
  const stand = ultimate ? 2.3 : 1.6;
  for (const [lx, lz, leanX, leanZ] of lamps) {
    spot(kit, now, windup + 0.5, ox + lx * stand, oy + lz * stand, ultimate ? 0.95 : 0.7, ultimate ? 5.2 : 4.4, teamHex, { leanX: -leanX, leanZ: -leanZ, radiusEnd: ultimate ? 0.7 : 0.5, hdr: ultimate ? 0.85 : 0.75, shafts: 1.4 });
  }
  groundRings(kit, now, windup + 0.1, ox, oy, ultimate ? 2.6 : 1.8, teamHex, { mode: RING.closing, count: ultimate ? 4 : 2, weight: 0.8 });
  // He rises onto his toes with the mic going up.
  kit.motion.push(unitId, now, { dirX: 0, dirZ: 1, lift: ultimate ? 0.16 : 0.08, life: windup + 0.1, attack: 0.9 });
  kit.lights.burst(now, ox, 1.6, oy, HALO_COBALT, ultimate ? 3.4 : 2.6, ultimate ? 1.3 : 0.9, windup + 0.2, windup * 0.7, 3);
  kit.sparks.starFlare(now, ox, 2.3, oy, HALO_SILVER, ultimate ? 0.9 : 0.6, windup + 0.06, 2.2);
}

/** The release: the equaliser ring at the exact radius, rings running out to it, glitter going up. */
export function encorePeak(kit: FxKit, now: number, unitId: number, ox: number, oy: number, radius: number, teamHex: number, ultimate: boolean): void {
  const R = Math.max(ultimate ? 3 : 1.6, radius);
  kit.kick(unitId, 0, 1, ultimate ? 7 : 4, ultimate ? 150 : 110);
  groundRings(kit, now, ultimate ? 0.8 : 0.55, ox, oy, R, teamHex, { count: ultimate ? 5 : 3, from: 0.25, gapAt: 2.2, pool: ultimate ? 1 : 0.6, hdr: 1.3, h: 0.1 });
  barRing(kit, now + 0.03, ultimate ? 1.3 : 0.8, ox, oy, R * 0.98, ultimate ? 2.4 : 1.4, teamHex, { mode: BARS.beat, hdr: 1.25 });
  if (ultimate) {
    // A second, lower ring inside turns the first into a stage rather than a fence.
    barRing(kit, now + 0.1, 1.0, ox, oy, R * 0.55, 1.1, teamHex, { mode: BARS.beat, hdr: 0.95, yaw: 0.11 });
    for (const [lx, lz, leanX, leanZ] of LAMPS) {
      spot(kit, now, 0.9, ox + lx * 2.3, oy + lz * 2.3, 0.7, 5.6, teamHex, { leanX: leanX * 0.6, leanZ: leanZ * 0.6, radiusEnd: 1.1, hdr: 0.8, shafts: 1.6 });
    }
  }
  kit.sparks.starFlare(now, ox, 2.4, oy, HALO_SILVER, ultimate ? 1.8 : 1.1, 0.16, 2.8);
  glints(kit, now, ox, 1.6, oy, teamHex, ultimate ? 46 : 18, ultimate ? 10 : 7, { x: 0, y: 1, z: 0, coneSpread: 1.5 }, 1.2);
  kit.sparks.embers(now, ox, oy, R * 0.8, teamHex, HALO_SILVER, kit.scaledCount(ultimate ? 22 : 8), 1.2, 0.4);
  kit.lights.burst(now, ox, 1.4, oy, HALO_COBALT, Math.max(4, R * 1.1), ultimate ? 2.8 : 1.9, ultimate ? 0.8 : 0.5, 0.015, 5);
  kit.lights.burst(now + 0.12, ox, 0.5, oy, teamHex, Math.max(3, R), 1.2, 0.9, 0.06, 3);
}
