// VOLTY's shots in flight, his Programs' contacts, his reactions and his Uplink.
// Uplink: the bolt-on-a-tile emblem under him fills like a battery while he shakes the can; when it is full the
// can blows and carries him up on a jet of fizz. He arrives the same way down, with a bounce.
import type { ActiveUplinkChannel } from "../uplinkState.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { aimOf, bolt, fizz, heldMark, mark, sheet, standingBolt, VOLTY_SPARK, VOLTY_WHITE, zap } from "./fizz.ts";
import { BOLT, MARK, SHEET } from "./shaders.ts";

/** Wide enough that the can's outline stands outside his team ring instead of under it. */
const EMBLEM_RADIUS = 2.5;
const BREAK_RED = 0xff3b5c;
/** A channel is redrawn every frame; its parts expire this long after the last frame that drew them. */
const HOLD = 0.1;
const UPLINK_TAG = 7400;
const SHOT_TAG = 7600;

/** A Program shot in flight, every frame it is visible: a jagged tail back toward where it was first seen. */
export function projectileFrame(kit: FxKit, now: number, id: number, sx: number, sy: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number, shed: boolean): void {
  const length = Math.min(3.2, Math.max(0.5, Math.hypot(x - sx, y - sy)));
  kit.emit("volty:bolts", now, HOLD, x - ux * length, h, y - uy * length, teamHex, VOLTY_SPARK, {
    sx0: 0.8,
    sy0: 1,
    sz0: length + 0.3,
    ry: Math.atan2(ux, uy),
    p1: BOLT.lightning,
    p2: 1.3,
    ex0: 0.8,
    ex1: length + 0.3,
    tag: SHOT_TAG + id,
  });
  kit.lights.hold(now, SHOT_TAG + id, x, h, y, VOLTY_SPARK, 2.4, 1.1, 0.1, 2);
  if (shed) fizz(kit, now, x - ux * 0.4, h, y - uy * 0.4, 0.15, 2, teamHex, 0.8);
}

/** Per-target contact of one of his Programs. */
export function programHit(kit: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, _shapeKind: string | undefined, ultimate: boolean): void {
  const { ux, uy } = aimOf(dx, dy);
  const scale = ultimate ? 1.4 : 1.1;
  mark(kit, now, 0.28, tx - ux * 0.3, th + 0.05, ty - uy * 0.3, 0.6 * scale, teamHex, MARK.pop, { grow: 1.6 });
  mark(kit, now, 0.6, tx, th + 0.4, ty, 0.42, teamHex, MARK.bubbles, { vy: 1.0, seed: targetId });
  kit.sparks.starFlare(now, tx - ux * 0.3, th, ty - uy * 0.3, VOLTY_WHITE, 1.2 * scale, 0.12, 2.3);
  zap(kit, now, tx, th, ty, ux, uy, ultimate ? 22 : 14, teamHex, 10);
  kit.lights.burst(now, tx, th, ty, VOLTY_SPARK, 3.0, ultimate ? 2.2 : 1.6, 0.34, 0.015, 4);
  kit.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: ultimate ? 0.3 : 0.2, tilt: 0.16, life: 0.3, attack: 0.2 });
  kit.triggerHitStop(targetId, now, ultimate ? 0.055 : 0.044);
}

/** He is hit: a squeak. A small pop on the side the hit came from, in the attacker's colour; the suit takes the rest. */
export function takeHit(kit: FxKit, now: number, _unitId: number, sx: number, sh: number, sy: number, dx: number, dy: number, attackerHex: number, heavy: boolean): void {
  const { ux, uy } = aimOf(dx, dy);
  mark(kit, now, heavy ? 0.26 : 0.2, sx - ux * 0.45, sh + 0.2, sy - uy * 0.45, heavy ? 0.5 : 0.36, attackerHex, MARK.pop, { grow: 1.4, intensity: 1.0 });
  if (heavy) fizz(kit, now, sx, sh, sy, 0.3, 5, attackerHex, 1.4);
}

/** A kill: the full emblem stamped on the road where the victim fell, and two bolt stickers (his two squeaks). */
export function kill(kit: FxKit, now: number, vx: number, vy: number, teamHex: number): void {
  sheet(kit, now, 1.5, vx, vy, EMBLEM_RADIUS, teamHex, SHEET.emblem, { ex0: 0, intensity: 1.3 });
  mark(kit, now, 0.7, vx - 0.35, 2.3, vy, 0.36, teamHex, MARK.bolt, { vy: 0.5 });
  mark(kit, now + 0.16, 0.7, vx + 0.35, 2.5, vy, 0.36, teamHex, MARK.bolt, { vy: 0.5 });
  fizz(kit, now, vx, 0.5, vy, 0.9, 14, teamHex, 2.0);
  kit.lights.burst(now, vx, 0.8, vy, VOLTY_SPARK, 3.4, 1.8, 0.7, 0.03, 3);
}

/** His death: the emblem drains while the suit deflates; a few last bubbles. */
export function death(kit: FxKit, now: number, sx: number, sy: number, teamHex: number): void {
  sheet(kit, now, 1.9, sx, sy, EMBLEM_RADIUS, teamHex, SHEET.emblem, { ex0: 1, intensity: 0.85 });
  mark(kit, now + 0.3, 1.1, sx, 0.8, sy, 0.5, teamHex, MARK.bubbles, { vy: 0.7, seed: 31 });
  kit.lights.burst(now, sx, 0.8, sy, teamHex, 3.0, 1.2, 0.9, 0.05, 3);
}

/** Seconds between two bursts of fizz for a channel at this progress and anticipation. */
export function uplinkMoteInterval(progress: number, anticipation: number): number {
  return anticipation > 0 ? 0.03 : progress < 0.5 ? 0.11 : 0.06;
}

/** One frame of a running channel; `mote` says whether fizz is due. */
export function uplinkChannel(kit: FxKit, now: number, ch: ActiveUplinkChannel, canX: number, canH: number, canZ: number, mote: boolean): void {
  kit.emit("volty:sheets", now, HOLD, ch.x, 0.096, ch.y, ch.teamColor, VOLTY_SPARK, {
    sx0: EMBLEM_RADIUS,
    sy0: 1,
    sz0: EMBLEM_RADIUS,
    p1: SHEET.emblem,
    p2: 1.0 + 0.35 * ch.anticipation,
    ex0: 3,
    ex1: EMBLEM_RADIUS,
    ex2: ch.progress,
    tag: UPLINK_TAG + ch.unitId,
  });
  heldMark(kit, now, ch.x, 2.7 + 0.25 * ch.progress, ch.y, 0.2 + 0.2 * ch.progress + 0.1 * ch.anticipation, ch.teamColor, MARK.bolt, UPLINK_TAG + 200 + ch.unitId, 0.9 + 0.5 * ch.progress);
  if (mote) fizz(kit, now, canX, canH, canZ, 0.2 + 0.2 * ch.progress, 1 + Math.round(2 * ch.progress + 2 * ch.anticipation), ch.teamColor, 1.6 + 1.6 * ch.progress);
  kit.lights.hold(now, UPLINK_TAG + ch.unitId, ch.x, 1.1, ch.y, VOLTY_SPARK, 2.8, 0.35 + 0.75 * ch.progress + 0.5 * ch.anticipation, 0.1, 2);
}

/** The can blows: a jet from the road up past him, the lid's shock under it. */
export function uplinkDepart(kit: FxKit, now: number, x: number, y: number, teamHex: number): void {
  standingBolt(kit, now, 0.5, x, y, 0.1, 7.5, 1.5, teamHex, BOLT.fizz);
  standingBolt(kit, now, 0.3, x, y, 0.1, 7.5, 1.1, teamHex, BOLT.lightning, true);
  sheet(kit, now, 0.6, x, y, EMBLEM_RADIUS * 1.2, teamHex, SHEET.lid, { flag: 1, intensity: 1.3 });
  mark(kit, now, 0.3, x, 0.8, y, 1.0, teamHex, MARK.pop, { grow: 1.5 });
  mark(kit, now, 0.6, x, 1.4, y, 0.2, teamHex, MARK.tab, { vx: 1.4, vy: 3.4, vz: 0.6 });
  fizz(kit, now, x, 0.4, y, 0.7, 22, teamHex, 3.2);
  kit.sparks.starFlare(now, x, 1.1, y, VOLTY_WHITE, 1.6, 0.14, 2.6);
  kit.lights.burst(now, x, 1.4, y, VOLTY_SPARK, 4.2, 2.6, 0.5, 0.015, 5);
}

/** He comes down on the pad (after an Uplink, and on re-entry): the jet first, then the bounce. */
export function uplinkArrive(kit: FxKit, now: number, x: number, y: number, teamHex: number): void {
  standingBolt(kit, now, 0.3, x, y, 0.1, 7.0, 1.2, teamHex, BOLT.lightning);
  sheet(kit, now + 0.08, 0.5, x, y, EMBLEM_RADIUS * 1.15, teamHex, SHEET.shock);
  sheet(kit, now + 0.1, 1.3, x, y, EMBLEM_RADIUS, teamHex, SHEET.emblem, { ex0: 2, intensity: 1.15 });
  mark(kit, now + 0.08, 0.3, x, 0.7, y, 0.9, teamHex, MARK.pop, { grow: 1.5 });
  mark(kit, now + 0.12, 0.8, x, 1.0, y, 0.5, teamHex, MARK.bubbles, { vy: 1.2, seed: 41 });
  fizz(kit, now + 0.08, x, 0.3, y, 0.8, 16, teamHex, 2.4);
  kit.lights.burst(now, x, 1.2, y, VOLTY_SPARK, 3.8, 2.2, 0.5, 0.02, 4);
}

/** The channel is broken: the can goes flat. The emblem empties in red and the fizz falls. */
export function uplinkBreak(kit: FxKit, now: number, x: number, y: number, _teamHex: number): void {
  sheet(kit, now, 0.9, x, y, EMBLEM_RADIUS, BREAK_RED, SHEET.emblem, { ex0: 1, intensity: 1.0 });
  mark(kit, now, 0.3, x, 1.2, y, 0.6, BREAK_RED, MARK.pop, { grow: 1.3, intensity: 0.9 });
  bolt(kit, now, 0.2, x - 0.6, y, x + 0.6, y, 1.2, 0.5, BREAK_RED, BOLT.lock);
}
