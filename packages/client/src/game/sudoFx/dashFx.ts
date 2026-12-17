// SUDO's dash (`stride`): a boost ring with her afterimage where she left, two wake ribbons that wipe along the
// path behind her, chevrons on the road ahead.
// Nothing is drawn on the figure itself: the lunge has to read as a clean silhouette.
import type * as THREE from "three";
import type { FxKit } from "./fxKit.ts";
import { SUDO_APRICOT } from "./fxKit.ts";
import type { HologramGhostPool } from "./ghostSnapshot.ts";
import { SparkKind } from "./sparks.ts";

/** How long the launch picture stands after the wind-up; the dash itself takes about a tenth of a second. */
const LAUNCH_HOLD = 0.5;

export function dashLaunch(
  kit: FxKit,
  ghosts: HologramGhostPool,
  now: number,
  unitId: number,
  ox: number,
  oy: number,
  ux: number,
  uy: number,
  yaw: number,
  dashLen: number,
  windup: number,
  teamHex: number,
  sourceRoot: THREE.Object3D | null | undefined,
): void {
  const life = windup + LAUNCH_HOLD;
  // She leans into the dash and straightens as she lands.
  kit.motion.push(unitId, now + windup, { dirX: ux, dirZ: uy, tilt: 0.3, life: 0.36, attack: 0.2 });
  kit.kick(unitId, ux, uy, 3.5, 100);

  kit.emit("seals", now, life, ox + ux * dashLen * 1.06, 0.092, oy + uy * dashLen * 1.06, teamHex, SUDO_APRICOT, {
    sx0: 0.8,
    sy0: 1.0,
    sz0: dashLen * 0.6,
    sx1: 0.84,
    sz1: dashLen * 0.66,
    ry: yaw,
    p1: 3,
    p2: 1.3,
    p3: 1.0,
  });
  kit.emit("spinners", now, life, ox, 1.04, oy, teamHex, SUDO_APRICOT, {
    sx0: 0.8,
    sx1: 1.2,
    rx: Math.PI * 0.36,
    ry: ux >= 0 ? -0.22 : 0.22,
    p1: now * 2.4,
    p2: 1.2,
  });
  ghosts.capture(now, sourceRoot, teamHex, SUDO_APRICOT, life, 1.5);
  kit.emit("dashRibbons", now + windup, LAUNCH_HOLD, ox, 0.06, oy, teamHex, SUDO_APRICOT, {
    sx0: 1.0,
    sy0: 1.0,
    sz0: dashLen * 0.92,
    sx1: 1.15,
    sy1: 1.1,
    sz1: dashLen * 0.92,
    ry: yaw,
    p1: 5.2,
    p2: 1.15,
    easePower: 3.0,
  });
  kit.lights.burst(now, ox, 1.1, oy, teamHex, 2.4, 1.6, life, 0.015, 4);
  kit.lights.burst(now + windup, ox + ux * dashLen * 0.6, 0.9, oy + uy * dashLen * 0.6, SUDO_APRICOT, 2.0, 1.2, LAUNCH_HOLD, 0.03, 3);
}

/** At the release: thin speed lines across the launch point, behind her. */
export function dashPeak(kit: FxKit, now: number, ox: number, oy: number, ux: number, uy: number, teamHex: number): void {
  for (let i = 0; i < kit.scaledCount(10); i++) {
    const side = (Math.random() - 0.5) * 2.2;
    const back = -1.4 + Math.random() * 1.6;
    kit.sparks.emit(
      now,
      SparkKind.Streak,
      ox + ux * back - uy * side,
      0.4 + Math.random() * 1.1,
      oy + uy * back + ux * side,
      -ux * (2.5 + Math.random() * 3),
      0,
      -uy * (2.5 + Math.random() * 3),
      i % 4 === 0 ? SUDO_APRICOT : teamHex,
      0.07 + Math.random() * 0.05,
      0.32 + Math.random() * 0.2,
      1.5,
      { gravity: 0, stretch: 7 },
    );
  }
  kit.sparks.embers(now, ox + ux * 1.2, oy + uy * 1.2, 1.4, teamHex, SUDO_APRICOT, kit.scaledCount(6), 0.9, 0.22);
}

/** While she is moving: a light under her and a few streaks left behind, none ahead of or on her. */
export function dashFrame(kit: FxKit, now: number, unitId: number, x: number, y: number, ux: number, uy: number, teamHex: number, emit: boolean): void {
  kit.lights.hold(now, 3000 + unitId, x, 0.88, y, teamHex, 2.4, 1.5, 0.09, 3);
  if (!emit) return;
  for (let i = 0; i < kit.scaledCount(3); i++) {
    const side = (Math.random() - 0.5) * 1.1;
    kit.sparks.emit(
      now,
      i === 0 ? SparkKind.Diamond : SparkKind.Streak,
      x - ux * 0.7 - uy * side,
      0.5 + Math.random() * 0.9,
      y - uy * 0.7 + ux * side,
      -ux * (5 + Math.random() * 4),
      0.2 + Math.random() * 0.8,
      -uy * (5 + Math.random() * 4),
      i === 1 ? SUDO_APRICOT : teamHex,
      0.09 + Math.random() * 0.06,
      0.26 + Math.random() * 0.14,
      1.6,
    );
  }
}
