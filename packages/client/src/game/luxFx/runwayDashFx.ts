// LUX's dash: a runway glide. A strip of runway lights comes on along the path ahead, a flash freezes her pose
// where she left (the exposure she leaves behind), two S-curves run down the strip beside her, and the fibre of
// her ponytail draws the line she took. Nothing is drawn on the figure itself.
import type * as THREE from "three";
import { SparkKind } from "../sudoFx/sparks.ts";
import { GROUND } from "./groundShader.ts";
import type { LuxKit } from "./draw.ts";
import { glitter, sparkle } from "./marks.ts";
import { LUX_CHAMPAGNE, LUX_PEARL } from "./palette.ts";
import { RIBBON } from "./ribbonShader.ts";

/** How long the launch picture stands after the wind-up; the dash itself takes about a tenth of a second. */
const LAUNCH_HOLD = 0.5;
const RUNWAY_HALF_WIDTH = 0.72;

export function dashLaunch(
  kit: LuxKit,
  now: number,
  unitId: number,
  ox: number,
  oy: number,
  ux: number,
  uy: number,
  yaw: number,
  length: number,
  windup: number,
  teamHex: number,
  sourceRoot: THREE.Object3D | null | undefined,
): void {
  const life = windup + LAUNCH_HOLD;
  // She leans into the glide and straightens as she arrives.
  kit.motion.push(unitId, now + windup, { dirX: ux, dirZ: uy, tilt: 0.22, life: 0.36, attack: 0.2 });
  kit.kick(unitId, ux, uy, 3.2, 100);

  const half = (length * 1.04) / 2;
  kit.emit("ground", now, life, ox + ux * half, 0.09, oy + uy * half, teamHex, LUX_CHAMPAGNE, {
    sx0: RUNWAY_HALF_WIDTH,
    sy0: 1,
    sz0: half,
    ry: yaw,
    p1: GROUND.runway,
    p2: 1.3,
    ex0: half / RUNWAY_HALF_WIDTH,
  });
  kit.ghost(now, sourceRoot, teamHex, life);
  sparkle(kit, now, ox, 1.5, oy, 0.7, 0.12);

  for (const side of [-1, 1] as const) {
    kit.emit("ribbons", now + windup, LAUNCH_HOLD * 0.8, ox - uy * side * 0.5, 0.75, oy + ux * side * 0.5, teamHex, LUX_CHAMPAGNE, {
      sx0: side * length * 0.4,
      sy0: length * 0.3,
      sz0: length * 0.96,
      ry: yaw,
      p1: 0.3,
      p2: 1.2,
      p3: RIBBON.gloss,
    });
  }
  kit.lights.burst(now, ox, 1.1, oy, LUX_PEARL, 2.4, 0.9, life, 0.015, 4);
  kit.lights.burst(now + windup, ox + ux * length * 0.6, 0.6, oy + uy * length * 0.6, LUX_PEARL, 2.2, 0.72, LAUNCH_HOLD, 0.03, 3);
}

/** At the release: glitter left hanging where she stood. */
export function dashPeak(kit: LuxKit, now: number, ox: number, oy: number, ux: number, uy: number): void {
  glitter(kit, now, ox, 1.0, oy, -ux, 0.3, -uy, 10, 3.5, 0.9);
  kit.sparks.embers(now, ox + ux * 1.2, oy + uy * 1.2, 1.3, LUX_PEARL, LUX_CHAMPAGNE, kit.scaledCount(6), 0.9, 0.22);
}

/** While she is moving: a light under her and a little glitter left behind, none ahead of or on her. */
export function dashFrame(kit: LuxKit, now: number, unitId: number, x: number, y: number, ux: number, uy: number, shed: boolean): void {
  kit.lights.hold(now, 3000 + unitId, x, 0.88, y, LUX_PEARL, 2.4, 0.84, 0.09, 3);
  if (!shed) return;
  for (let i = 0; i < kit.scaledCount(2); i++) {
    const side = (Math.random() - 0.5) * 0.9;
    kit.sparks.emit(now, SparkKind.Diamond, x - ux * 0.6 - uy * side, 0.4 + Math.random() * 1.0, y - uy * 0.6 + ux * side, -ux * 2, 0.4, -uy * 2, i === 0 ? LUX_PEARL : LUX_CHAMPAGNE, 0.07 + Math.random() * 0.05, 0.4, 1.6, { gravity: 1.5, drag: 3 });
  }
}
