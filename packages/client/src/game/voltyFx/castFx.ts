// VOLTY's Programs by shape, as stadium stunts. Line: the T-shirt cannon, one fat bolt down a marked lane.
// Cone: a fan of fizz sprayed from both mittens. Ground area: the lobbed can lands and its lid pops.
// Target: a lock line to the target and a bolt along it. Move: he rides his own fizz.
// The build's telegraph shows the exact area; these draw the stunt on top of it and leave the floor dark.
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { bolt, fizz, mark, sheet, standingBolt, VOLTY_SPARK, VOLTY_WHITE, zap } from "./fizz.ts";
import { BOLT, MARK, SHEET } from "./shaders.ts";

/** Height the lobbed can drops from, metres. */
const LOB_HEIGHT = 5.5;

function halfAngleOf(c: CastShape): number {
  return Math.max(0.2, ((c.angleDeg || 60) * Math.PI) / 360);
}

function lineReach(c: CastShape): number {
  return Math.max(3, c.length || c.radius || 8);
}

/** Line, key press: the lane marks itself out from the can's mouth, which fizzes. */
export function lineAnticipation(kit: FxKit, now: number, c: CastShape): void {
  const reach = lineReach(c);
  const half = Math.max(0.3, (c.width || 0.6) * 0.5 + 0.12);
  sheet(kit, now, c.windup + 0.06, c.ox + c.ux * reach * 0.5, c.oy + c.uy * reach * 0.5, reach * 0.5, c.teamHex, SHEET.lane, { yaw: c.yaw, halfWidth: half, ex2: half });
  mark(kit, now, c.windup + 0.05, c.mx, c.mh + 0.2, c.my, 0.36, c.teamHex, MARK.bubbles, { vy: 0.5, seed: 3 });
  kit.lights.burst(now, c.mx, c.mh, c.my, VOLTY_SPARK, 2.2, 1.0, c.windup + 0.08, c.windup * 0.9, 2);
}

/** Line, release: the bolt, the muzzle's pop, a scorch down the lane. The kickback is in his clip. */
export function lineRelease(kit: FxKit, now: number, c: CastShape): void {
  const reach = lineReach(c);
  const half = Math.max(0.3, (c.width || 0.6) * 0.5 + 0.12);
  const ex = c.ox + c.ux * reach;
  const ez = c.oy + c.uy * reach;
  kit.kick(c.unitId, c.ux, c.uy, 5.5, 120);
  mark(kit, now, 0.24, c.mx + c.ux * 0.2, c.mh, c.my + c.uy * 0.2, 0.85, c.teamHex, MARK.pop, { grow: 1.5 });
  mark(kit, now, 0.5, c.mx, c.mh + 0.1, c.my, 0.2, c.teamHex, MARK.tab, { vx: -c.ux * 2.2, vy: 3.2, vz: -c.uy * 2.2 });
  bolt(kit, now, 0.3, c.mx, c.my, ex, ez, Math.max(0.9, c.mh), 1.5, c.teamHex, BOLT.lightning, true, 1.4);
  bolt(kit, now + 0.05, 0.26, c.mx, c.my, ex, ez, Math.max(0.9, c.mh) - 0.1, 0.8, c.teamHex, BOLT.lightning, true, 1.0);
  sheet(kit, now, 0.6, c.ox + c.ux * reach * 0.5, c.oy + c.uy * reach * 0.5, reach * 0.5, c.teamHex, SHEET.lane, { yaw: c.yaw, halfWidth: half, ex2: half, flag: 1 });
  for (let i = 1; i <= 3; i++) {
    const f = i / 3.4;
    mark(kit, now + 0.04 * i, 0.55, c.ox + c.ux * reach * f, 1.0, c.oy + c.uy * reach * f, 0.4, c.teamHex, MARK.bubbles, { vy: 0.8, seed: i * 5 });
  }
  fizz(kit, now, c.mx, c.mh, c.my, 0.3, 10, c.teamHex);
  kit.lights.burst(now, c.mx + c.ux * 0.8, 1.0, c.my + c.uy * 0.8, VOLTY_SPARK, 3.2, 2.2, 0.32, 0.015, 4);
  kit.lights.burst(now + 0.05, c.ox + c.ux * reach * 0.6, 0.9, c.oy + c.uy * reach * 0.6, c.teamHex, 3.0, 1.6, 0.36, 0.02, 3);
}

/** Cone, key press: the fan's outline opens from his hands. */
export function coneAnticipation(kit: FxKit, now: number, c: CastShape): void {
  const reach = Math.max(2.5, c.radius || c.length || 5);
  sheet(kit, now, c.windup + 0.06, c.ox, c.oy, reach, c.teamHex, SHEET.fan, { yaw: c.yaw, ex0: halfAngleOf(c) });
  kit.lights.burst(now, c.ox + c.ux, 1.0, c.oy + c.uy, VOLTY_SPARK, 2.2, 0.9, c.windup + 0.1, c.windup * 0.8, 2);
}

/** Cone, release: the spray races out to the arc; jets from both mittens, bubbles across the fan. */
export function coneRelease(kit: FxKit, now: number, c: CastShape): void {
  const reach = Math.max(2.5, c.radius || c.length || 5);
  const half = halfAngleOf(c);
  kit.kick(c.unitId, c.ux, c.uy, 5, 110);
  sheet(kit, now, 0.55, c.ox, c.oy, reach, c.teamHex, SHEET.fan, { yaw: c.yaw, ex0: half, flag: 1, intensity: 1.25 });
  for (const turn of [-0.7, -0.25, 0.25, 0.7]) {
    const a = c.yaw + turn * half;
    bolt(kit, now, 0.34, c.ox + Math.sin(a) * 0.5, c.oy + Math.cos(a) * 0.5, c.ox + Math.sin(a) * reach * 0.96, c.oy + Math.cos(a) * reach * 0.96, 1.0, 0.9, c.teamHex, BOLT.fizz);
  }
  for (let i = 0; i < 4; i++) {
    const a = c.yaw + (Math.random() - 0.5) * 2 * half * 0.8;
    const rr = reach * (0.45 + Math.random() * 0.5);
    mark(kit, now + 0.05 + i * 0.03, 0.6, c.ox + Math.sin(a) * rr, 0.9, c.oy + Math.cos(a) * rr, 0.42, c.teamHex, MARK.bubbles, { vy: 0.9, seed: i * 3 + 1 });
  }
  fizz(kit, now, c.ox + c.ux * reach * 0.5, 0.8, c.oy + c.uy * reach * 0.5, reach * 0.45, 14, c.teamHex);
  kit.lights.burst(now, c.ox + c.ux * reach * 0.5, 1.0, c.oy + c.uy * reach * 0.5, VOLTY_SPARK, 3.0, 1.8, 0.4, 0.02, 3);
  kit.lights.burst(now, c.ox + c.ux * reach * 0.9, 0.6, c.oy + c.uy * reach * 0.9, c.teamHex, 2.2, 1.1, 0.36, 0.04, 2);
}

/** Ground area, key press: the lid's outline on the spot, and the can he lobbed coming down on it. */
export function circleAnticipation(kit: FxKit, now: number, c: CastShape): void {
  const radius = Math.max(1, c.radius || 1.5);
  sheet(kit, now, c.windup + 0.05, c.ax, c.ay, radius, c.teamHex, SHEET.lid);
  mark(kit, now, c.windup, c.ax, LOB_HEIGHT, c.ay, 0.42, c.teamHex, MARK.can, { vy: -(LOB_HEIGHT - 0.5) / c.windup });
  kit.lights.burst(now, c.ax, 0.6, c.ay, VOLTY_SPARK, radius + 1, 0.8, c.windup + 0.1, c.windup * 0.9, 2);
}

/** Ground area, release: the can lands, the lid pops, a bolt stands in the fizz. */
export function circleRelease(kit: FxKit, now: number, c: CastShape): void {
  const radius = Math.max(1, c.radius || 1.5);
  kit.kick(c.unitId, c.ux, c.uy, 5.5, 120);
  sheet(kit, now, 0.6, c.ax, c.ay, radius * 1.08, c.teamHex, SHEET.lid, { flag: 1, intensity: 1.3 });
  standingBolt(kit, now, 0.26, c.ax, c.ay, 0.1, 3.4, 1.3, c.teamHex, BOLT.lightning);
  mark(kit, now, 0.28, c.ax, 0.9, c.ay, radius * 0.75, c.teamHex, MARK.pop, { grow: 1.5 });
  for (let i = 0; i < 3; i++) {
    const a = (i / 3) * Math.PI * 2 + 0.5;
    mark(kit, now + 0.06, 0.7, c.ax + Math.cos(a) * radius * 0.5, 0.7, c.ay + Math.sin(a) * radius * 0.5, 0.45, c.teamHex, MARK.bubbles, { vy: 1.1, seed: i * 2 + 4 });
  }
  fizz(kit, now, c.ax, 0.4, c.ay, radius * 0.8, 16, c.teamHex, 2.2);
  kit.sparks.starFlare(now, c.ax, 0.9, c.ay, VOLTY_WHITE, 1.4, 0.12, 2.4);
  kit.lights.burst(now, c.ax, 0.9, c.ay, VOLTY_SPARK, radius + 2.2, 2.4, 0.42, 0.015, 4);
  kit.lights.burst(now, c.ax, 0.3, c.ay, c.teamHex, radius + 1.4, 1.3, 0.5, 0.03, 3);
}

/** Target, key press: the lock line from the can to the target and a small lid under it. */
export function targetAnticipation(kit: FxKit, now: number, c: CastShape): void {
  bolt(kit, now, c.windup + 0.04, c.mx, c.my, c.ax, c.ay, 1.05, 0.5, c.teamHex, BOLT.lock);
  sheet(kit, now, c.windup + 0.05, c.ax, c.ay, 0.95, c.teamHex, SHEET.lid);
}

/** Target, release: the bolt along the lock line, the pop on the target, and his bolt sticker over it. */
export function targetRelease(kit: FxKit, now: number, c: CastShape): void {
  kit.kick(c.unitId, c.ux, c.uy, 3.5, 100);
  bolt(kit, now, 0.22, c.mx, c.my, c.ax, c.ay, 1.1, 1.0, c.teamHex, BOLT.lightning, true, 1.35);
  mark(kit, now, 0.26, c.ax, 1.15, c.ay, 0.7, c.teamHex, MARK.pop, { grow: 1.5 });
  mark(kit, now + 0.1, 0.7, c.ax, 2.35, c.ay, 0.34, c.teamHex, MARK.bolt, { vy: 0.35 });
  sheet(kit, now, 0.4, c.ax, c.ay, 1.2, c.teamHex, SHEET.shock);
  zap(kit, now, c.ax, 1.1, c.ay, c.ux, c.uy, 16, c.teamHex);
  kit.lights.burst(now, c.ax, 1.1, c.ay, VOLTY_SPARK, 3.0, 2.0, 0.34, 0.015, 4);
}

/** Move, key press: the can goes off behind him; a shock where he stood. */
export function dashLaunch(kit: FxKit, now: number, c: CastShape, dashLength: number): void {
  kit.kick(c.unitId, c.ux, c.uy, 3.5, 100);
  sheet(kit, now + c.windup, 0.4, c.ox, c.oy, 1.2, c.teamHex, SHEET.shock);
  mark(kit, now + c.windup, 0.22, c.ox - c.ux * 0.3, 0.8, c.oy - c.uy * 0.3, 0.55, c.teamHex, MARK.pop, { grow: 1.4 });
  bolt(kit, now + c.windup, 0.5, c.ox - c.ux * 0.4, c.oy - c.uy * 0.4, c.ox + c.ux * dashLength * 0.9, c.oy + c.uy * dashLength * 0.9, 0.5, 1.3, c.teamHex, BOLT.fizz);
  kit.lights.burst(now + c.windup, c.ox, 0.7, c.oy, VOLTY_SPARK, 2.6, 1.5, 0.3, 0.015, 3);
}

/** Move, release (he is under way): bubbles hang where he went. */
export function dashPeak(kit: FxKit, now: number, c: CastShape): void {
  fizz(kit, now, c.ox, 0.7, c.oy, 0.5, 8, c.teamHex);
  mark(kit, now, 0.6, c.ox, 0.9, c.oy, 0.45, c.teamHex, MARK.bubbles, { vy: 0.8, seed: 9 });
}

/** Every frame he moves at dash speed: fizz shed along the way; the crest leads, so nothing is drawn ahead. */
export function dashFrame(kit: FxKit, now: number, _unitId: number, x: number, y: number, ux: number, uy: number, teamHex: number, emit: boolean): void {
  if (!emit) return;
  fizz(kit, now, x - ux * 0.5, 0.7, y - uy * 0.5, 0.25, 3, teamHex, 1.0);
  mark(kit, now, 0.4, x - ux * 0.7, 0.8, y - uy * 0.7, 0.3, teamHex, MARK.bubbles, { seed: Math.floor(now * 30) % 17 });
}
