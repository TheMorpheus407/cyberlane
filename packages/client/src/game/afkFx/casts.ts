// AFK's Programs by shape (`docs/characters/afk.md`): twin battery along a line, radar sweep over a cone, mortar
// onto an area, a painted lock on one target. Each has a telegraph that is drawn while the rig moves into place and
// a release on the server's release. The self cast and the ultimate are in `ultimate.ts`, the dash in `dash.ts`.
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { CORE_WHITE } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { keyChips } from "./basicAttack.ts";
import { AFK_BRICK, AFK_KEY_WHITE, FACE_CAMERA_RX, KEYCAPS, lineBetween, PIXELS, PixelMode, PlateMode, PLATES, RailMode, RAILS } from "./palette.ts";

/** Sideways distance of each arm's line from his centre line. */
const ARM_SPREAD = 0.34;
const ARM_HEIGHT = 1.8;
/** The mortar's block falls this fast; it starts as high as the wind-up is long. */
const MORTAR_FALL = 26;

function reach(c: CastShape): number {
  return c.length > 0.2 ? c.length : Math.max(3, Math.hypot(c.ax - c.ox, c.ay - c.oy));
}

// ------------------------------------------------------------------------------------------------ line
/** Two dotted sight lines run out from the arms and a bracket marks where they end. */
export function lineAnticipation(fx: FxKit, now: number, c: CastShape): void {
  const length = reach(c);
  const nx = c.uy;
  const ny = -c.ux;
  for (const side of [-1, 1]) {
    fx.emit(RAILS, now, c.windup + 0.04, c.ox + nx * ARM_SPREAD * side + c.ux * 0.6, 1.0, c.oy + ny * ARM_SPREAD * side + c.uy * 0.6, c.teamHex, AFK_BRICK, {
      sx0: 0.09,
      sy0: 0.09,
      sz0: length - 0.6,
      ry: c.yaw,
      p1: RailMode.Dotted,
      p2: 1.0,
      ex0: length - 0.6,
      ex1: 0.42,
      ex2: 9,
      ex3: 1.6,
    });
  }
  const half = Math.max(0.5, c.width * 0.5 + 0.2);
  fx.emit(PLATES, now, c.windup + 0.12, c.ox + c.ux * length, 0.07, c.oy + c.uy * length, c.teamHex, AFK_BRICK, { sx0: half, sz0: half, ry: c.yaw, p1: PlateMode.Brackets, p2: 1.3, ex0: 0.8, ex1: 3.5, ex2: 0.45 });
  fx.lights.hold(now, 3000 + c.unitId, c.mx, c.mh, c.my, c.teamHex, 2.2, 0.7, c.windup, 2);
}

/** Both arms fire: two solid rails with pulses running down them, square flashes at the muzzles, he is pushed back. */
export function lineRelease(fx: FxKit, now: number, c: CastShape): void {
  const length = reach(c);
  const nx = c.uy;
  const ny = -c.ux;
  fx.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.14, tilt: 0.1, life: 0.3 });
  fx.kick(c.unitId, -c.ux, -c.uy, 7, 130);
  for (const side of [-1, 1]) {
    const sx = c.ox + nx * ARM_SPREAD * side + c.ux * 0.7;
    const sz = c.oy + ny * ARM_SPREAD * side + c.uy * 0.7;
    const line = lineBetween(sx, ARM_HEIGHT, sz, c.ox + c.ux * length, 1.0, c.oy + c.uy * length);
    fx.emit(RAILS, now, 0.3, sx, ARM_HEIGHT, sz, c.teamHex, AFK_BRICK, { sx0: 0.3, sy0: 0.3, sz0: line.length, ry: line.ry, rx: line.rx, p1: RailMode.Solid, p2: 2.0, ex0: line.length, ex1: 0.7, ex2: 46, ex3: 9 });
    fx.emit(PLATES, now, 0.16, sx, ARM_HEIGHT, sz, c.teamHex, AFK_BRICK, { sx0: 0.14, sz0: 0.14, sx1: 0.56, sz1: 0.56, rx: Math.PI / 2, ry: c.yaw, p1: PlateMode.SquareRing, p2: 2.1, ex0: 3, ex3: 1, easePower: 3 });
    fx.sparks.starFlare(now, sx, ARM_HEIGHT, sz, CORE_WHITE, 0.6, 0.1, 2.1);
  }
  for (const along of [0.25, 0.6, 0.95]) {
    fx.lights.burst(now, c.ox + c.ux * length * along, 0.9, c.oy + c.uy * length * along, c.teamHex, 3.0, 1.5, 0.3, 0.012, 3);
  }
}

/** A Program shot in flight: a keycap block that turns in quarter steps, a dotted line back to where it started. */
export function shotFlight(fx: FxKit, now: number, projId: number, sx: number, sy: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number, shed: boolean): void {
  const yaw = Math.atan2(ux, uy) + Math.floor(now * 9) * (Math.PI / 2);
  fx.emit(KEYCAPS, now, 0.09, x, h, y, teamHex, AFK_KEY_WHITE, { sx0: 0.62, sy0: 0.62, sz0: 0.62, ry: yaw, rx: -0.6, p2: 1.5, ex0: 1, tag: 40000 + projId });
  const back = Math.min(4.5, Math.hypot(x - sx, y - sy));
  if (back > 0.5) {
    fx.emit(RAILS, now, 0.09, x - ux * back, h, y - uy * back, teamHex, AFK_BRICK, { sx0: 0.14, sy0: 0.14, sz0: back - 0.4, ry: Math.atan2(ux, uy), p1: RailMode.Dotted, p2: 1.5, ex0: back - 0.4, ex1: 0.36, ex2: -22, tag: 50000 + projId });
  }
  fx.lights.hold(now, 40000 + projId, x, h, y, teamHex, 2.6, 1.1, 0.09, 2);
  if (shed) fx.sparks.emit(now, SparkKind.Diamond, x - ux * 0.3, h, y - uy * 0.3, -ux * 1.5, 0.6, -uy * 1.5, shed && Math.random() < 0.5 ? AFK_KEY_WHITE : teamHex, 0.07, 0.3, 1.5, { gravity: 5, vRot: 10 });
}

// ------------------------------------------------------------------------------------------------ cone
function coneHalf(c: CastShape): number {
  return ((c.angleDeg > 1 ? c.angleDeg : 70) * Math.PI) / 360;
}

/** The cone's two edges as sight lines and its floor filling with pixels from the rim. */
export function coneAnticipation(fx: FxKit, now: number, c: CastShape): void {
  const range = c.radius > 0.2 ? c.radius : reach(c);
  const half = coneHalf(c);
  for (const side of [-1, 1]) {
    fx.emit(RAILS, now, c.windup + 0.04, c.ox, 0.3, c.oy, c.teamHex, AFK_BRICK, { sx0: 0.08, sy0: 0.08, sz0: range, ry: c.yaw + half * side, p1: RailMode.Dotted, p2: 1.0, ex0: range, ex1: 0.4, ex2: 8, ex3: 1.8 });
  }
  fx.emit(PIXELS, now, c.windup + 0.05, c.ox, 0.05, c.oy, c.teamHex, AFK_BRICK, { sx0: range, sz0: range, ry: c.yaw, p1: PixelMode.Grid, p2: 0.8, p3: 1, ex0: 14, ex1: 1, ex2: 1, ex3: half });
}

/** The sweep: two rails cross the cone against each other and the floor flashes once. */
export function coneRelease(fx: FxKit, now: number, c: CastShape): void {
  const range = c.radius > 0.2 ? c.radius : reach(c);
  const half = coneHalf(c);
  const life = 0.22;
  fx.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.07, tilt: 0.05, life: 0.24 });
  fx.kick(c.unitId, c.ux, c.uy, 5, 110);
  for (const side of [-1, 1]) {
    fx.emit(RAILS, now, life, c.ox, 1.0, c.oy, c.teamHex, AFK_BRICK, { sx0: 0.24, sy0: 0.24, sz0: range, ry: c.yaw + half * side, vry: (-2 * half * side) / life, p1: RailMode.Solid, p2: 1.9, ex0: range, ex1: 0.6, ex2: 30 });
  }
  fx.emit(PIXELS, now, 0.34, c.ox, 0.06, c.oy, c.teamHex, AFK_BRICK, { sx0: range, sz0: range, ry: c.yaw, p1: PixelMode.Grid, p2: 1.5, p3: 2, ex0: 14, ex2: 1, ex3: half });
  fx.lights.burst(now, c.ox + c.ux * range * 0.55, 0.9, c.oy + c.uy * range * 0.55, c.teamHex, range * 0.8, 1.7, 0.3, 0.012, 3);
}

// ------------------------------------------------------------------------------------------------ circle
/** The mortar: a line up from the emitter, brackets on the area, and the block already on its way down. */
export function circleAnticipation(fx: FxKit, now: number, c: CastShape): void {
  const radius = Math.max(1.2, c.radius);
  fx.emit(RAILS, now, Math.min(0.2, c.windup), c.mx, c.mh, c.my, c.teamHex, AFK_BRICK, { sx0: 0.16, sy0: 0.16, sz0: 7, rx: -Math.PI / 2, p1: RailMode.Dotted, p2: 1.6, ex0: 7, ex1: 0.4, ex2: 40, ex3: 2.5 });
  fx.emit(PLATES, now, c.windup + 0.1, c.ax, 0.07, c.ay, c.teamHex, AFK_BRICK, { sx0: radius * 1.05, sz0: radius * 1.05, ry: c.yaw, p1: PlateMode.Brackets, p2: 1.4, ex0: 0.9, ex1: 3.5, ex2: 0.4 });
  fx.emit(PLATES, now, c.windup, c.ax, 0.06, c.ay, c.teamHex, AFK_BRICK, { sx0: radius, sz0: radius, ry: c.yaw, p1: PlateMode.SquareRing, p2: 0.8, ex0: 2, ex1: 14, ex2: 1.2 });
  const size = radius * 0.8;
  fx.emit(KEYCAPS, now, c.windup, c.ax, MORTAR_FALL * c.windup + size * 0.3, c.ay, c.teamHex, AFK_KEY_WHITE, { sx0: size, sy0: size, sz0: size, vy: -MORTAR_FALL, ry: c.yaw + Math.PI / 4, p2: 1.5, ex0: 1 });
}

/** The block lands: pressed flat, a square shock around it, the floor's pixels flash, chips fly. */
export function circleRelease(fx: FxKit, now: number, c: CastShape): void {
  const radius = Math.max(1.2, c.radius);
  const size = radius * 0.8;
  fx.kick(c.unitId, 0, 1, 6, 140);
  fx.emit(KEYCAPS, now, 0.34, c.ax, size * 0.28, c.ay, c.teamHex, AFK_KEY_WHITE, { sx0: size, sy0: size, sz0: size, sx1: size * 1.12, sz1: size * 1.12, sy1: size * 0.3, vy: -size * 0.5, ry: c.yaw + Math.PI / 4, p2: 1.8, easePower: 4 });
  for (const [grow, life, turn] of [
    [1.25, 0.42, 0],
    [1.0, 0.3, Math.PI / 4],
  ] as const) {
    fx.emit(PLATES, now, life, c.ax, 0.07, c.ay, c.teamHex, AFK_BRICK, { sx0: radius * 0.4, sz0: radius * 0.4, sx1: radius * grow, sz1: radius * grow, ry: c.yaw + turn, p1: PlateMode.SquareRing, p2: 1.8, ex0: 4, ex3: 1, easePower: 3 });
  }
  fx.emit(PIXELS, now, 0.4, c.ax, 0.06, c.ay, c.teamHex, AFK_BRICK, { sx0: radius, sz0: radius, ry: c.yaw, p1: PixelMode.Grid, p2: 1.3, p3: 4, ex0: 12, ex1: 2, ex2: 1 });
  fx.sparks.starFlare(now, c.ax, 0.5, c.ay, CORE_WHITE, 1.3, 0.12, 2.3);
  for (let i = 0; i < 4; i++) {
    const a = c.yaw + (i * Math.PI) / 2;
    keyChips(fx, now, c.ax + Math.sin(a) * size * 0.5, 0.3, c.ay + Math.cos(a) * size * 0.5, Math.sin(a), Math.cos(a), 5, 5.5, c.teamHex);
  }
  fx.sparks.embers(now, c.ax, c.ay, radius * 0.8, c.teamHex, AFK_BRICK, fx.scaledCount(8), 0.9, 0.2);
  fx.lights.burst(now, c.ax, 0.8, c.ay, c.teamHex, radius * 1.6, 2.2, 0.4, 0.012, 4);
}

// ------------------------------------------------------------------------------------------------ target
/** The screen arm paints the lock: a dotted line from his left shoulder to the target, brackets closing on it. */
export function targetAnticipation(fx: FxKit, now: number, c: CastShape): void {
  const sx = c.ox - c.uy * ARM_SPREAD + c.ux * 0.6;
  const sz = c.oy + c.ux * ARM_SPREAD + c.uy * 0.6;
  const line = lineBetween(sx, ARM_HEIGHT, sz, c.ax, 1.15, c.ay);
  fx.emit(RAILS, now, c.windup + 0.06, sx, ARM_HEIGHT, sz, c.teamHex, AFK_BRICK, { sx0: 0.09, sy0: 0.09, sz0: line.length, ry: line.ry, rx: line.rx, p1: RailMode.Dotted, p2: 1.3, ex0: line.length, ex1: 0.3, ex2: 14, ex3: 2.2 });
  // the brackets are closed (42 % of their life) when the wind-up ends
  fx.emit(PLATES, now, c.windup / 0.42, c.ax, 1.15, c.ay, c.teamHex, AFK_BRICK, { sx0: 1.5, sz0: 1.5, rx: FACE_CAMERA_RX, p1: PlateMode.Brackets, p2: 1.6, ex0: 0.5, ex1: 3.5, ex2: 0.5 });
  fx.lights.hold(now, 3000 + c.unitId, c.ax, 1.2, c.ay, c.teamHex, 2.4, 0.6, c.windup, 2);
}

/** Locked: the emitter's shot comes straight down the painted line and the brackets snap shut. */
export function targetRelease(fx: FxKit, now: number, c: CastShape): void {
  const sx = c.ox + c.uy * ARM_SPREAD + c.ux * 0.7;
  const sz = c.oy - c.ux * ARM_SPREAD + c.uy * 0.7;
  const line = lineBetween(sx, ARM_HEIGHT, sz, c.ax, 1.15, c.ay);
  fx.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.08, tilt: 0.06, life: 0.24 });
  fx.kick(c.unitId, -c.ux, -c.uy, 5, 110);
  fx.emit(RAILS, now, 0.28, sx, ARM_HEIGHT, sz, c.teamHex, AFK_BRICK, { sx0: 0.26, sy0: 0.26, sz0: line.length, ry: line.ry, rx: line.rx, p1: RailMode.Solid, p2: 2.0, ex0: line.length, ex1: 0.6, ex2: 44, ex3: 10 });
  fx.emit(PLATES, now, 0.3, c.ax, 1.15, c.ay, c.teamHex, AFK_BRICK, { sx0: 0.8, sz0: 0.8, sx1: 1.05, sz1: 1.05, rx: FACE_CAMERA_RX, p1: PlateMode.SquareRing, p2: 2.0, ex0: 4, ex3: 1, easePower: 3 });
  fx.sparks.starFlare(now, sx, ARM_HEIGHT, sz, CORE_WHITE, 0.55, 0.1, 2.1);
  fx.lights.burst(now, c.ax, 1.1, c.ay, c.teamHex, 3.0, 1.9, 0.32, 0.012, 4);
}
