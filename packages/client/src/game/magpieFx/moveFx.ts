// MAGPIE's dash and her self-cast (`docs/characters/magpie.md`): she leads headlong with the shoulder, boots
// grinding sparks off the road; for a self-cast she explodes from a crouch into a double-fist V. An ultimate
// announces itself with the same V at twice the size, a gear stamped under her and the road cracking around her.
import type * as THREE from "three";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { GROUND, RUST, SPARK_YELLOW } from "./palette.ts";
import { chips, gearFlash, mark, ROAD, swing, weldGlare, weldSparks } from "./scrap.ts";

const UPRIGHT = Math.PI / 2;

/** Dash, key press: she drops her shoulder; a gear kicks off the road behind her and her afterimage stays. */
export function dashLaunch(fx: FxKit, now: number, unitId: number, ox: number, oy: number, ux: number, uy: number, yaw: number, dashLen: number, windup: number, teamHex: number, sourceRoot: THREE.Object3D | null): void {
  fx.motion.push(unitId, now + windup, { dirX: ux, dirZ: uy, tilt: 0.34, life: 0.4, attack: 0.2 });
  fx.kick(unitId, ux, uy, 4, 110);
  gearFlash(fx, now, windup + 0.3, ox - ux * 0.5, 0.9, oy - uy * 0.5, teamHex, 0.5, 1.15, yaw, UPRIGHT);
  fx.ghosts.capture(now, sourceRoot, teamHex, RUST, windup + 0.34, 1.4);
  // The scrape she is about to leave: a fissure along the path, narrow.
  mark(fx, now + windup, 0.9, ox + ux * dashLen * 0.5, oy + uy * dashLen * 0.5, teamHex, GROUND.fissure, 0.34, dashLen * 0.5, yaw);
  weldSparks(fx, now, ox, 0.1, oy, -ux, 0.6, -uy, 8, 6, 0.6);
  fx.lights.burst(now, ox, 0.9, oy, RUST, 2.4, 1.4, windup + 0.3, 0.015, 3);
}

/** Dash, release: the clank of the launch. */
export function dashPeak(fx: FxKit, now: number, ox: number, oy: number, ux: number, uy: number, teamHex: number): void {
  weldGlare(fx, now, ox, 0.5, oy, 0.6);
  chips(fx, now, ox, 0.4, oy, -ux, 0.6, -uy, 6, 5, teamHex);
}

/** Every frame of the tackle: sparks ground off the road by her boots, a short saw arc off the leading shoulder. */
export function dashFrame(fx: FxKit, now: number, unitId: number, x: number, y: number, ux: number, uy: number, teamHex: number, emit: boolean): void {
  fx.lights.hold(now, 4000 + unitId, x, 0.5, y, RUST, 2.6, 1.2, 0.1, 2);
  if (!emit) return;
  weldSparks(fx, now, x - ux * 0.3, 0.08, y - uy * 0.3, -ux, 0.5, -uy, 3, 6, 0.5);
  swing(fx, now, 0.2, x, 1.15, y, teamHex, { yaw: Math.atan2(ux, uy), pitch: -0.2, roll: UPRIGHT - 0.5, dir: -1, radius: 0.95, carry: 0.2 });
}

/** Self-cast or ultimate, key press: she crouches; a gear tightens on the road under her, sparks gather. */
export function roarAnticipation(fx: FxKit, now: number, unitId: number, ox: number, oy: number, teamHex: number, windup: number, ultimate: boolean): void {
  const size = ultimate ? 1.25 : 1;
  gearFlash(fx, now, windup + 0.06, ox, ROAD + 0.02, oy, teamHex, 1.7 * size, 0.95 * size, 0, 0, ultimate ? 10 : 7);
  fx.motion.push(unitId, now, { dirX: 0, dirZ: 1, lift: 0, tilt: 0.1, life: windup + 0.04, attack: 0.8 });
  fx.lights.burst(now, ox, 0.6, oy, RUST, 2.4 * size, 1.0, windup + 0.1, windup * 0.8, 2);
}

/**
 * Self-cast or ultimate, release: two saw arcs go up left and right of her into a V, a gear flies off the road,
 * sparks fountain. The ultimate cracks the road to `radius` and leaves its gear turning.
 */
export function roarRelease(fx: FxKit, now: number, unitId: number, ox: number, oy: number, radius: number, teamHex: number, ultimate: boolean): void {
  const size = ultimate ? 1.2 : 1;
  fx.motion.push(unitId, now, { dirX: 0, dirZ: 1, lift: ultimate ? 0.3 : 0.2, life: 0.4, attack: 0.3 });
  fx.kick(unitId, 0, 1, ultimate ? 8 : 4.5, ultimate ? 170 : 120);
  // The V faces the camera: both arcs stand in the plane across the view, one leaning to each side.
  for (const side of [1, -1] as const) {
    swing(fx, now, ultimate ? 0.6 : 0.46, ox + side * 0.25, 0.9, oy, teamHex, {
      yaw: (side * Math.PI) / 2,
      pitch: -0.95,
      roll: UPRIGHT,
      dir: 1,
      radius: 1.15 * size,
      carry: 0.5,
      hdr: ultimate ? 1.6 : 1.4,
    });
  }
  gearFlash(fx, now, 0.4, ox, 0.3, oy, teamHex, 0.6 * size, 1.7 * size, 0, 0, 4);
  weldGlare(fx, now, ox, 1.9, oy, 0.9 * size, 0.14);
  weldSparks(fx, now, ox, 1.2, oy, 0, 1.8, 0, ultimate ? 26 : 14, ultimate ? 10 : 7.5, 1.1);
  chips(fx, now, ox, 0.6, oy, 0, 1.5, 0, ultimate ? 12 : 6, 6, teamHex, 1.3);
  fx.lights.burst(now, ox, 1.2, oy, RUST, 3.2 * size, ultimate ? 2.4 : 1.6, 0.5, 0.012, 5);
  if (!ultimate) return;
  const R = Math.max(2.4, radius);
  mark(fx, now, 1.8, ox, oy, teamHex, GROUND.crater, R, R, Math.random() * Math.PI * 2);
  fx.sparks.embers(now + 0.2, ox, oy, R * 0.8, RUST, SPARK_YELLOW, fx.scaledCount(12), 1.2, 0.2);
  fx.lights.burst(now, ox, 0.8, oy, teamHex, R + 2, 1.6, 0.9, 0.04, 4);
}
