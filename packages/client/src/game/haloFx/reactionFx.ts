// What happens to HALO and what he leaves behind: taking a hit (a sound ring between him and the attacker, in the
// attacker's colour), a kill (he signs the spot: his autograph, one looping line, written on the road), and his
// fall (the follow-spot on him goes out and his waveform runs flat: "Please don't use that take").
import type { FxKit } from "../sudoFx/fxKit.ts";
import { aimOf, barRow, glints, groundRings, HALO_COBALT, HALO_SILVER, spot, standingRings } from "./draw.ts";
import { autographPoint } from "./geometries.ts";
import { BARS } from "./stageShaders.ts";

/** Seconds the pen takes for the autograph, and how long the signature stays in all. */
export const SIGN_WRITE_S = 0.55;
const SIGN_LIFE_S = 1.7;
const SIGN_HALF_WIDTH = 1.5;

/** A hit on HALO from direction (`dx`, `dy`) (attacker to him). */
export function takeHit(kit: FxKit, now: number, unitId: number, sx: number, sh: number, sy: number, dx: number, dy: number, attackerHex: number, heavy: boolean): void {
  const { ux, uy, yaw } = aimOf(dx, dy);
  kit.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.2 : 0.12, tilt: heavy ? 0.14 : 0.08, life: 0.26, attack: 0.2 });
  const guard = heavy ? 0.95 : 0.8;
  const ix = sx - ux * guard;
  const iy = sy - uy * guard;
  standingRings(kit, now, heavy ? 0.32 : 0.26, ix, sh, iy, yaw, heavy ? 0.9 : 0.7, attackerHex, { count: heavy ? 3 : 2, from: 0.3, gapAt: -1.2, weight: 0.9 });
  kit.sparks.starFlare(now, ix, sh, iy, HALO_SILVER, heavy ? 0.8 : 0.55, 0.1, 2.0);
  kit.sparks.burst(now, ix, sh, iy, attackerHex, HALO_SILVER, kit.scaledCount(heavy ? 10 : 6), 6, { x: -ux, y: 0.4, z: -uy, coneSpread: 1.0 }, 0.9, 1.6);
  kit.lights.burst(now, ix, sh, iy, attackerHex, 2.0, heavy ? 1.4 : 1.1, 0.28, 0.015, 3);
}

/** A kill by HALO at the victim's place: the autograph, a ring round it, a glint running with the pen. */
export function kill(kit: FxKit, now: number, vx: number, vy: number, teamHex: number): void {
  kit.emit("halo:sign", now, SIGN_LIFE_S, vx, 0.1, vy, teamHex, HALO_COBALT, {
    sx0: SIGN_HALF_WIDTH,
    sy0: 1,
    sz0: SIGN_HALF_WIDTH,
    p1: SIGN_WRITE_S / SIGN_LIFE_S,
    p2: 1.25,
  });
  groundRings(kit, now, 0.7, vx, vy, 2.3, teamHex, { count: 2, from: 0.5, gapAt: 2.6, weight: 0.8, hdr: 1.0 });
  spot(kit, now, 1.2, vx, vy, 1.6, 6, teamHex, { hdr: 0.9, radiusEnd: 1.2 });
  // The pen sets down with a glint where the line starts.
  const [px, pz] = autographPoint(0);
  kit.sparks.starFlare(now, vx + px * SIGN_HALF_WIDTH, 0.16, vy + pz * SIGN_HALF_WIDTH, HALO_SILVER, 0.5, 0.14, 2.2);
  kit.sparks.embers(now, vx, vy, 1.6, HALO_SILVER, teamHex, kit.scaledCount(10), 1.4, 0.22);
  kit.lights.burst(now, vx, 1.2, vy, HALO_COBALT, 2.8, 1.8, 0.9, 0.015, 4);
}

/** HALO falls: the spot on him closes to nothing, the waveform beside him runs flat, the barcode is read. */
export function death(kit: FxKit, now: number, sx: number, sy: number, teamHex: number): void {
  spot(kit, now, 0.9, sx, sy, 1.5, 6.5, teamHex, { radiusEnd: 0.08, hdr: 1.1, shafts: 0.6 });
  barRow(kit, now, 1.5, sx, sy + 1.25, 1.7, 1.25, teamHex, { mode: BARS.flatline, hdr: 1.1 });
  groundRings(kit, now, 0.8, sx, sy, 2.2, teamHex, { count: 2, from: 0.6, gapAt: 1.0, weight: 0.7, hdr: 0.85 });
  kit.emit("halo:code", now + 0.2, 1.3, sx - 1.1, 0.07, sy - 1.0, teamHex, HALO_COBALT, { sx0: 0.5, sy0: 1, sz0: 2.2, ry: Math.PI / 2, p2: 0.9 });
  glints(kit, now, sx, 1.0, sy, teamHex, 12, 5, { x: 0, y: 1, z: 0, coneSpread: 1.2 }, 0.9);
  kit.lights.burst(now, sx, 1.2, sy, HALO_COBALT, 2.6, 1.4, 0.9, 0.02, 3);
}
