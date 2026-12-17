// HALO's dash: the stage slide. He leaves an afterimage where he pushed off, a low wave line runs along the floor
// under the slide, and rings open where he started and where he stops. Nothing is drawn on the figure itself.
import type * as THREE from "three";
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { glints, groundRings, HALO_COBALT, wave } from "./draw.ts";
import { WAVE } from "./shaders.ts";

/** How long the launch picture stands after the wind-up; the slide itself takes about a tenth of a second. */
const LAUNCH_HOLD = 0.5;
const FLOOR_H = 0.1;

export function slideLaunch(kit: FxKit, now: number, c: CastShape, sourceRoot: THREE.Object3D | null): void {
  const life = c.windup + LAUNCH_HOLD;
  // He leans back into the slide (feet first) and comes up as he stops.
  kit.motion.push(c.unitId, now + c.windup, { dirX: -c.ux, dirZ: -c.uy, tilt: 0.24, life: 0.36, attack: 0.2 });
  kit.kick(c.unitId, c.ux, c.uy, 3.5, 100);
  kit.ghosts.capture(now, sourceRoot, c.teamHex, HALO_COBALT, life, 1.4);
  groundRings(kit, now, life * 0.7, c.ox, c.oy, 1.3, c.teamHex, { count: 2, from: 0.4, weight: 0.8 });
  kit.lights.burst(now, c.ox, 0.8, c.oy, HALO_COBALT, 2.4, 1.5, life, 0.015, 4);
}

/** At the release: a second afterimage as he goes, the wave along the floor under the slide, the ring where he stops. */
export function slidePeak(kit: FxKit, now: number, c: CastShape, dashLength: number, sourceRoot: THREE.Object3D | null): void {
  kit.ghosts.capture(now, sourceRoot, HALO_COBALT, c.teamHex, 0.34, 1.2);
  wave(kit, now, LAUNCH_HOLD, c.ox, FLOOR_H, c.oy, c.yaw, dashLength, 1.1, c.teamHex, { mode: WAVE.pulse, perMetre: 0.7, amp: 0.7, packet: 0.9, hdr: 1.2 });
  const ex = c.ox + c.ux * dashLength;
  const ey = c.oy + c.uy * dashLength;
  groundRings(kit, now + 0.08, 0.46, ex, ey, 1.5, c.teamHex, { count: 3, from: 0.3, gapAt: c.yaw + Math.PI });
  kit.lights.burst(now + 0.08, ex, 0.7, ey, c.teamHex, 2.2, 1.2, 0.4, 0.03, 3);
}

/** Every frame at dash speed: a floor light under him and glints off his boots. */
export function slideFrame(kit: FxKit, now: number, unitId: number, x: number, y: number, ux: number, uy: number, teamHex: number, emit: boolean): void {
  kit.lights.hold(now, 3000 + unitId, x, 0.4, y, HALO_COBALT, 2.2, 1.3, 0.09, 2);
  if (emit) glints(kit, now, x - ux * 0.3, 0.12, y - uy * 0.3, teamHex, 2, 3.5, { x: -ux, y: 0.5, z: -uy, coneSpread: 0.7 }, 0.7);
}
