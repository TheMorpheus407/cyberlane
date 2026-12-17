// OMA's aimed Programs, one drawing tool per shape (`docs/characters/oma.md`): a surveyor's level sight for lines,
// a measured compass sweep for cones, a ferrule stamp for ground areas, a cane-tip mark for targeted casts.
// Each draws the exact area the rules use; the middle of every area stays dark so the targets in it read.
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { line, mark, OMA_BRASS, OMA_CREAM, OMA_SKY, sheet } from "./draft.ts";
import { LINE, MARK, SHEET } from "./shaders.ts";

/** Share of the compass sheet's life after which its arm has crossed the cone. */
const COMPASS_SWEEP = 0.26;
const COMPASS_LIFE = 1.1;

function lineLength(c: CastShape): number {
  return Math.max(3, c.length || Math.hypot(c.ax - c.ox, c.ay - c.oy));
}

/** Line, key press: the level comes up over the cane and the sight runs out along the aim. */
export function sightAnticipation(kit: FxKit, now: number, c: CastShape): void {
  const length = lineLength(c);
  // The level stands beside her, off the line she sights along.
  mark(kit, now, c.windup + 0.12, c.ox + c.uy * 1.15, 1.4, c.oy - c.ux * 1.15, 0.6, c.teamHex, MARK.level);
  line(kit, now, c.windup + 0.1, c.mx, c.my, c.ox + c.ux * length, c.oy + c.uy * length, Math.max(0.9, c.mh), Math.max(0.8, c.width), c.teamHex, LINE.sight, 0.9);
  kit.lights.burst(now, c.mx, c.mh, c.my, OMA_SKY, 2.0, 0.8, c.windup + 0.1, c.windup * 0.8, 2);
}

/** Line, release: the sight snaps shut on its centre and a dimension line states the length. */
export function sightRelease(kit: FxKit, now: number, c: CastShape): void {
  const length = lineLength(c);
  const ex = c.ox + c.ux * length;
  const ez = c.oy + c.uy * length;
  kit.kick(c.unitId, c.ux, c.uy, 4, 100);
  kit.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.06, tilt: 0.04, life: 0.22 });
  line(kit, now, 0.4, c.mx, c.my, ex, ez, Math.max(0.9, c.mh), Math.max(1.0, c.width * 1.3), c.teamHex, LINE.sight, 1.15);
  line(kit, now + 0.04, 0.5, c.ox + c.ux * 0.9, c.oy + c.uy * 0.9, ex, ez, 0.12, 0.6, c.teamHex, LINE.dimension, 1.0);
  mark(kit, now, 0.26, c.mx, c.mh, c.my, 0.85, c.teamHex, MARK.dial);
  kit.sparks.starFlare(now, c.mx, c.mh, c.my, OMA_CREAM, 0.6, 0.12, 2.2);
  kit.lights.burst(now, c.ox + c.ux * length * 0.35, 1.0, c.oy + c.uy * length * 0.35, c.teamHex, 2.6, 1.5, 0.34, 0.015, 3);
  kit.lights.burst(now + 0.05, c.ox + c.ux * length * 0.8, 0.8, c.oy + c.uy * length * 0.8, OMA_SKY, 2.2, 1.0, 0.3, 0.02, 2);
}

/** A Program shot in flight: a rule from where it left to where it is, and a tick shed sideways now and then. */
export function sightFlight(kit: FxKit, now: number, id: number, sx: number, sy: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number, shed: boolean): void {
  const dx = x - sx;
  const dz = y - sy;
  const length = Math.hypot(dx, dz);
  if (length > 0.4) {
    kit.emit("oma:lines", now, 0.09, sx, h, sy, teamHex, OMA_SKY, { sx0: 0.5, sy0: 1, sz0: length, ry: Math.atan2(dx, dz), p1: LINE.rule, p2: 1.2, ex0: 0.5, ex1: length, tag: 7300 + (id % 100) });
  }
  kit.lights.hold(now, 7300 + (id % 100), x, h, y, teamHex, 2.2, 1.0, 0.09, 2);
  if (shed) {
    const side = Math.random() < 0.5 ? -1 : 1;
    kit.sparks.emit(now, SparkKind.Streak, x, h, y, uy * side * 2.4 - ux, 0.5, -ux * side * 2.4 - uy, OMA_CREAM, 0.07, 0.18, 1.8);
  }
}

function halfAngleOf(c: CastShape): number {
  return Math.max(0.2, ((c.angleDeg || 60) * Math.PI) / 360);
}

/** Cone: the compass arm crosses the sector so that it arrives at the far edge on the release, or soon after. */
export function compassAnticipation(kit: FxKit, now: number, c: CastShape): void {
  const reach = Math.max(2.5, c.radius || c.length || 5);
  const start = now + Math.max(0, c.windup - COMPASS_LIFE * COMPASS_SWEEP);
  sheet(kit, start, COMPASS_LIFE, c.ox, c.oy, reach, c.teamHex, SHEET.compass, { yaw: c.yaw, ex0: halfAngleOf(c), flag: 1, intensity: 1.2 });
  kit.sparks.starFlare(now, c.mx, c.mh, c.my, OMA_CREAM, 0.5, c.windup + 0.05, 2.0);
  kit.lights.burst(now, c.ox + c.ux * 1.2, 1.0, c.oy + c.uy * 1.2, OMA_SKY, 2.2, 0.8, c.windup + 0.1, c.windup * 0.8, 2);
}

export function compassRelease(kit: FxKit, now: number, c: CastShape): void {
  const reach = Math.max(2.5, c.radius || c.length || 5);
  const half = halfAngleOf(c);
  kit.kick(c.unitId, c.ux, c.uy, 4.5, 110);
  kit.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, slide: 0.1, tilt: 0.1, life: 0.34, attack: 0.25 });
  // The two edges of the sector as dimension lines, and the rounds of a knitted row thrown off the arc.
  for (const side of [-1, 1]) {
    const a = c.yaw + half * side;
    line(kit, now, 0.42, c.ox + Math.sin(a) * 0.5, c.oy + Math.cos(a) * 0.5, c.ox + Math.sin(a) * reach, c.oy + Math.cos(a) * reach, 0.5, 0.55, c.teamHex, LINE.dimension, 1.0);
  }
  for (let i = 0; i < kit.scaledCount(9); i++) {
    const a = c.yaw + (Math.random() - 0.5) * 2 * half * 0.92;
    const sx = Math.sin(a);
    const sz = Math.cos(a);
    const speed = 2.5 + Math.random() * 3;
    kit.sparks.emit(now + 0.05, i % 3 === 0 ? SparkKind.Streak : SparkKind.Ember, c.ox + sx * reach * 0.97, 0.5 + Math.random() * 0.7, c.oy + sz * reach * 0.97, sx * speed, 0.8 + Math.random(), sz * speed, i % 2 === 0 ? OMA_SKY : OMA_CREAM, 0.09 + Math.random() * 0.05, 0.36 + Math.random() * 0.2, 1.7);
  }
  kit.lights.burst(now, c.ox + c.ux * reach * 0.55, 1.0, c.oy + c.uy * reach * 0.55, c.teamHex, 2.6, 1.6, 0.4, 0.02, 3);
  kit.lights.burst(now, c.ox + c.ux * reach * 0.9, 0.6, c.oy + c.uy * reach * 0.9, OMA_SKY, 2.0, 1.0, 0.34, 0.04, 2);
}

/** Ground area, key press: the pen draws the circle at the aim point while the cane goes up. */
export function stampAnticipation(kit: FxKit, now: number, c: CastShape): void {
  const R = Math.max(0.8, c.radius);
  sheet(kit, now, (c.windup + 0.08) / 0.7, c.ax, c.ay, R, c.teamHex, SHEET.stamp, { yaw: c.yaw, intensity: 0.9 });
  kit.sparks.starFlare(now, c.mx, c.mh, c.my, OMA_CREAM, 0.5, c.windup + 0.05, 2.0);
  kit.lights.burst(now, c.ax, 0.8, c.ay, OMA_SKY, 2.2, 0.8, c.windup + 0.12, c.windup * 0.8, 2);
}

/** Ground area, release: the ferrule comes down; the ring flashes, ticks jump off the pavement along its rim. */
export function stampRelease(kit: FxKit, now: number, c: CastShape): void {
  const R = Math.max(0.8, c.radius);
  kit.kick(c.unitId, 0, 1, 5.5, 120);
  kit.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, slide: 0.05, tilt: 0.12, life: 0.3, attack: 0.2 });
  sheet(kit, now, 1.3, c.ax, c.ay, R, c.teamHex, SHEET.stamp, { yaw: c.yaw, flag: 1, intensity: 1.3 });
  mark(kit, now, 0.34, c.ax, 0.5, c.ay, Math.min(1.8, R * 0.7), c.teamHex, MARK.dial, 1.3);
  const ticks = 10;
  for (let i = 0; i < kit.scaledCount(ticks); i++) {
    const a = (i / ticks) * Math.PI * 2 + 0.3;
    kit.sparks.emit(now + 0.03, SparkKind.Streak, c.ax + Math.cos(a) * R, 0.15, c.ay + Math.sin(a) * R, Math.cos(a) * 0.8, 3.5 + Math.random() * 2.5, Math.sin(a) * 0.8, i % 2 === 0 ? OMA_BRASS : OMA_CREAM, 0.09, 0.3 + Math.random() * 0.15, 1.8, { gravity: 9 });
  }
  kit.sparks.embers(now + 0.08, c.ax, c.ay, R, OMA_SKY, OMA_CREAM, kit.scaledCount(7), 0.9, 0.3);
  kit.lights.burst(now, c.ax, 1.0, c.ay, c.teamHex, 2.6, 1.8, 0.45, 0.015, 4);
  kit.lights.burst(now, c.ox, 1.2, c.oy, OMA_SKY, 1.8, 0.8, 0.3, 0.015, 2);
}

/** Targeted cast, key press: a crosshair drops onto the aim point and a dotted line runs to it from the cane. */
export function markAnticipation(kit: FxKit, now: number, c: CastShape): void {
  const hold = c.windup + 0.14;
  mark(kit, now, hold, c.ax, 1.2, c.ay, 1.15, c.teamHex, MARK.crosshair);
  sheet(kit, now, hold, c.ax, c.ay, 1.15, c.teamHex, SHEET.mark, { intensity: 1.0 });
  line(kit, now, hold, c.mx, c.my, c.ax, c.ay, Math.max(0.9, c.mh), 0.5, c.teamHex, LINE.dotted, 1.0);
  kit.lights.burst(now, c.ax, 1.0, c.ay, OMA_SKY, 2.0, 0.8, hold, c.windup * 0.8, 2);
}

/** Targeted cast, release: the caliper closes on the mark and the distance is noted. */
export function markRelease(kit: FxKit, now: number, c: CastShape): void {
  kit.kick(c.unitId, c.ux, c.uy, 4, 100);
  mark(kit, now, 0.4, c.ax, 1.2, c.ay, 1.25, c.teamHex, MARK.caliper, 1.4);
  line(kit, now, 0.44, c.ox + c.ux * 0.9, c.oy + c.uy * 0.9, c.ax - c.ux * 0.5, c.ay - c.uy * 0.5, 0.9, 0.55, c.teamHex, LINE.dimension, 1.1);
  kit.sparks.starFlare(now, c.ax, 1.2, c.ay, OMA_CREAM, 0.7, 0.12, 2.2);
  kit.lights.burst(now, c.ax, 1.1, c.ay, c.teamHex, 2.6, 1.6, 0.36, 0.015, 4);
}
