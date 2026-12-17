// AFK's self cast and ultimate (both arms cross over his head and snap apart: the script runs) and his dash (the
// arms fold back as thrusters; he does not run, he is carried, and a few of his frames are left behind).
import type * as THREE from "three";
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { CORE_WHITE } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { keyChips } from "./basicAttack.ts";
import { AFK_BRICK, AFK_KEY_WHITE, Emote, FACE_CAMERA_RX, KEYCAPS, PIXELS, PixelMode, PlateMode, PLATES, RailMode, RAILS } from "./palette.ts";

/** Height of the display that opens over his head for the ultimate. */
const DISPLAY_HEIGHT = 3.75;

// ------------------------------------------------------------------------------------------------ self / ultimate
/** The floor fills with pixels toward him and brackets close around his feet; the ultimate opens a display above. */
export function selfAnticipation(fx: FxKit, now: number, c: CastShape, ultimate: boolean): void {
  const radius = Math.max(ultimate ? 3.2 : 2.2, c.radius);
  fx.emit(PIXELS, now, c.windup + 0.05, c.ox, 0.05, c.oy, c.teamHex, AFK_BRICK, { sx0: radius, sz0: radius, p1: PixelMode.Grid, p2: 0.9, p3: 5, ex0: ultimate ? 18 : 12, ex1: 1, ex2: 1 });
  fx.emit(PLATES, now, c.windup / 0.42, c.ox, 0.07, c.oy, c.teamHex, AFK_BRICK, { sx0: radius, sz0: radius, p1: PlateMode.Brackets, p2: 1.5, ex0: 0.42, ex1: 3.5, ex2: 0.4 });
  if (ultimate) {
    fx.emit(PIXELS, now, c.windup + 0.7, c.ox, DISPLAY_HEIGHT, c.oy, c.teamHex, AFK_KEY_WHITE, { sx0: 0.3, sz0: 0.3, sx1: 0.62, sz1: 0.62, rx: FACE_CAMERA_RX, p1: PixelMode.Emote, p2: 2.0, ex0: Emote.Play, easePower: 5 });
  }
  fx.lights.hold(now, 3000 + c.unitId, c.ox, 1.2, c.oy, c.teamHex, radius, 0.8, c.windup, 3);
}

/** Run: square shock fronts leave him, the floor flashes, a ring of keys comes up out of the road. */
export function selfRelease(fx: FxKit, now: number, c: CastShape, ultimate: boolean): void {
  const radius = Math.max(ultimate ? 3.2 : 2.2, c.radius);
  fx.kick(c.unitId, 0, 1, ultimate ? 10 : 6, ultimate ? 200 : 140);
  const fronts = ultimate
    ? ([
        [1.0, 0.46, 0],
        [1.18, 0.6, Math.PI / 4],
        [1.34, 0.76, 0],
      ] as const)
    : ([
        [1.0, 0.4, 0],
        [1.15, 0.52, Math.PI / 4],
      ] as const);
  for (const [grow, life, turn] of fronts) {
    fx.emit(PLATES, now, life, c.ox, 0.07, c.oy, c.teamHex, AFK_BRICK, { sx0: 0.5, sz0: 0.5, sx1: radius * grow, sz1: radius * grow, ry: turn, p1: PlateMode.SquareRing, p2: 2.0, ex0: 4, ex1: turn > 0 ? 10 : 0, ex2: 1.5, ex3: 1, easePower: 2.6 });
  }
  fx.emit(PIXELS, now, 0.5, c.ox, 0.06, c.oy, c.teamHex, AFK_BRICK, { sx0: radius, sz0: radius, p1: PixelMode.Grid, p2: 1.3, p3: 6, ex0: ultimate ? 18 : 12, ex1: 2, ex2: 1 });
  const keys = ultimate ? 8 : 4;
  for (let i = 0; i < keys; i++) {
    const a = (i / keys) * Math.PI * 2 + Math.PI / keys;
    const r = radius * 0.62;
    fx.emit(KEYCAPS, now, 0.75, c.ox + Math.sin(a) * r, 0.1, c.oy + Math.cos(a) * r, c.teamHex, AFK_KEY_WHITE, { sx0: 0.2, sy0: 0.2, sz0: 0.2, sx1: 0.5, sy1: 0.5, sz1: 0.5, vy: 2.0, ry: a, vry: Math.PI, p2: 1.5, easePower: 4 });
    keyChips(fx, now, c.ox + Math.sin(a) * r, 0.2, c.oy + Math.cos(a) * r, Math.sin(a), Math.cos(a), ultimate ? 4 : 3, 4.5, c.teamHex);
  }
  fx.sparks.starFlare(now, c.ox, 2.4, c.oy, CORE_WHITE, ultimate ? 1.6 : 1.0, 0.14, 2.4);
  fx.sparks.embers(now, c.ox, c.oy, radius * 0.9, c.teamHex, AFK_BRICK, fx.scaledCount(ultimate ? 16 : 8), 1.1, 0.2);
  fx.lights.burst(now, c.ox, 1.4, c.oy, c.teamHex, radius * 1.8, ultimate ? 2.8 : 2.0, 0.5, 0.012, 5);
  fx.lights.burst(now, c.ox, 0.4, c.oy, AFK_BRICK, radius, 1.2, 0.7, 0.02, 3);
}

// ------------------------------------------------------------------------------------------------ dash
/** Launch: two thruster lines behind him and the frame he leaves. */
export function dashLaunch(fx: FxKit, now: number, c: CastShape, sourceRoot: THREE.Object3D | null): void {
  const nx = c.uy;
  const ny = -c.ux;
  fx.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, tilt: 0.16, life: 0.3, attack: 0.3 });
  for (const side of [-1, 1]) {
    fx.emit(RAILS, now, 0.24, c.ox + nx * 0.34 * side - c.ux * 0.35, 1.75, c.oy + ny * 0.34 * side - c.uy * 0.35, c.teamHex, AFK_BRICK, { sx0: 0.26, sy0: 0.26, sz0: 1.9, ry: c.yaw + Math.PI, rx: 0.3, p1: RailMode.Solid, p2: 1.9, ex0: 1.9, ex1: 0.3, ex2: 26, ex3: 6 });
  }
  fx.emit(PLATES, now, 0.3, c.ox, 0.07, c.oy, c.teamHex, AFK_BRICK, { sx0: 0.4, sz0: 0.4, sx1: 1.1, sz1: 1.1, ry: c.yaw, p1: PlateMode.SquareRing, p2: 1.6, ex0: 4, ex1: 8, ex3: 1, easePower: 3 });
  if (sourceRoot) fx.ghosts.capture(now, sourceRoot, c.teamHex, AFK_KEY_WHITE, 0.42, 1.3);
  fx.lights.burst(now, c.ox - c.ux * 0.8, 1.2, c.oy - c.uy * 0.8, c.teamHex, 2.6, 1.6, 0.26, 0.012, 3);
}

/** Every frame of the dash: a dashed track on the road behind him and exhaust squares from the thrusters. */
export function dashFrame(fx: FxKit, now: number, unitId: number, x: number, y: number, ux: number, uy: number, teamHex: number, emit: boolean): void {
  fx.lights.hold(now, 5000 + unitId, x - ux * 0.6, 1.3, y - uy * 0.6, teamHex, 2.4, 1.0, 0.1, 2);
  if (!emit) return;
  fx.emit(RAILS, now, 0.34, x - ux * 1.0, 0.1, y - uy * 1.0, teamHex, AFK_BRICK, { sx0: 0.2, sy0: 0.05, sz0: 1.0, ry: Math.atan2(ux, uy), p1: RailMode.Dotted, p2: 1.3, ex0: 1.0, ex1: 0.4, ex2: 0 });
  for (const side of [-1, 1]) {
    fx.sparks.emit(now, SparkKind.Diamond, x + uy * 0.34 * side - ux * 0.5, 1.7, y - ux * 0.34 * side - uy * 0.5, -ux * 3.5, -0.4, -uy * 3.5, side > 0 ? AFK_KEY_WHITE : teamHex, 0.09, 0.3, 1.7, { gravity: 2, drag: 2, vRot: 8 });
  }
}
