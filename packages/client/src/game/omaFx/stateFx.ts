// What happens around OMA rather than what she aims: Uplink and re-entry, the contact of her Programs, taking a
// hit, a kill, her death. The Uplink is a countdown sheet under her and a spirit level beside her whose bubble comes
// to rest as the channel completes; a kill is stamped "approved" with her emblem, her own death is struck out.
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import type { ActiveUplinkChannel } from "../uplinkState.ts";
import { aimOf, heldMark, line, mark, OMA_BRASS, OMA_CREAM, OMA_SKY, sheet, standingLine } from "./draft.ts";
import { LINE, MARK, SHEET } from "./shaders.ts";

const UPLINK_RADIUS = 1.45;
/** The Uplink's spirit level hangs beside her, clear of her health bar. */
const LEVEL_SIDE = 1.25;

export function uplinkMoteInterval(progress: number, anticipation: number): number {
  return anticipation > 0 ? 0.03 : progress < 0.5 ? 0.11 : 0.06;
}

export function uplinkChannel(kit: FxKit, now: number, ch: ActiveUplinkChannel, levelHeight: number, mote: boolean): void {
  sheet(kit, now, 0.09, ch.x, ch.y, UPLINK_RADIUS, ch.teamColor, SHEET.countdown, { ex0: ch.progress, ex2: ch.anticipation, intensity: 0.95 + 0.35 * ch.anticipation, tag: 7400 + ch.unitId });
  heldMark(kit, now, ch.x + LEVEL_SIDE, levelHeight, ch.y, 0.6, ch.teamColor, MARK.level, 7400 + ch.unitId, ch.progress, 1.0 + 0.4 * ch.anticipation);
  kit.lights.hold(now, 7400 + ch.unitId, ch.x, 0.8, ch.y, OMA_SKY, 2.6, 0.5 + 0.7 * ch.progress + 0.6 * ch.anticipation, 0.09, 2);
  if (mote) {
    const a = Math.random() * Math.PI * 2;
    const rr = UPLINK_RADIUS * (0.55 + Math.random() * 0.4);
    kit.sparks.emit(now, SparkKind.Ember, ch.x + Math.cos(a) * rr, 0.15, ch.y + Math.sin(a) * rr, 0, 1.2 + 1.6 * ch.progress, 0, Math.random() < 0.5 ? OMA_SKY : OMA_CREAM, 0.08, 0.7, 1.6);
  }
}

export function uplinkDepart(kit: FxKit, now: number, x: number, y: number, teamHex: number): void {
  standingLine(kit, now, 0.5, x, y, 0.05, 7.5, 0.7, teamHex, LINE.sight, 1.5);
  sheet(kit, now, 0.7, x, y, UPLINK_RADIUS, teamHex, SHEET.stamp, { flag: 1, intensity: 1.3 });
  kit.sparks.starFlare(now, x, 1.4, y, OMA_CREAM, 1.0, 0.14, 2.4);
  kit.sparks.embers(now + 0.05, x, y, UPLINK_RADIUS, OMA_SKY, OMA_CREAM, kit.scaledCount(8), 0.9, 0.3);
  kit.lights.burst(now, x, 1.4, y, teamHex, 3.4, 2.0, 0.45, 0.015, 4);
}

export function uplinkArrive(kit: FxKit, now: number, x: number, y: number, teamHex: number): void {
  sheet(kit, now, 1.1, x, y, UPLINK_RADIUS, teamHex, SHEET.seal, { ex0: 2, intensity: 1.25 });
  standingLine(kit, now, 0.42, x, y, 0.05, 6, 0.6, teamHex, LINE.sight, 1.3);
  mark(kit, now + 0.08, 0.3, x, 0.4, y, 1.0, teamHex, MARK.dial, 1.2);
  kit.sparks.embers(now + 0.1, x, y, UPLINK_RADIUS, OMA_SKY, OMA_CREAM, kit.scaledCount(8), 1.0, 0.3);
  kit.lights.burst(now, x, 1.2, y, teamHex, 3.2, 1.8, 0.5, 0.02, 4);
}

export function uplinkBreak(kit: FxKit, now: number, x: number, y: number, teamHex: number): void {
  sheet(kit, now, 0.5, x, y, UPLINK_RADIUS, teamHex, SHEET.seal, { ex0: 1, intensity: 1.0 });
  kit.lights.burst(now, x, 1.0, y, teamHex, 2.4, 1.0, 0.3, 0.015, 2);
}

/** Per-target contact of one of her Programs: the caliper on the target, sized by how heavy the cast is. */
export function programHit(kit: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, _shapeKind: string | undefined, ultimate: boolean): void {
  const { ux, uy } = aimOf(dx, dy);
  const size = ultimate ? 0.85 : 0.75;
  mark(kit, now, ultimate ? 0.32 : 0.28, tx - ux * 0.3, th, ty - uy * 0.3, size, teamHex, MARK.caliper, 1.35);
  mark(kit, now, 0.26, tx, th, ty, size * 1.2, teamHex, MARK.dial, 1.0);
  for (let i = 0; i < kit.scaledCount(ultimate ? 12 : 8); i++) {
    const side = (Math.random() - 0.5) * 1.8;
    const speed = 3 + Math.random() * 4;
    kit.sparks.emit(now, SparkKind.Streak, tx, th, ty, (ux + uy * side) * speed, 0.8 + Math.random() * 1.8, (uy - ux * side) * speed, i % 3 === 0 ? OMA_CREAM : OMA_BRASS, 0.08, 0.24 + Math.random() * 0.14, 1.9);
  }
  kit.sparks.starFlare(now, tx - ux * 0.3, th, ty - uy * 0.3, OMA_CREAM, ultimate ? 0.9 : 0.6, 0.11, 2.3);
  kit.lights.burst(now, tx, th, ty, teamHex, ultimate ? 3.2 : 2.6, ultimate ? 2.0 : 1.5, 0.34, 0.015, 4);
  kit.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: ultimate ? 0.26 : 0.16, tilt: ultimate ? 0.2 : 0.12, life: 0.28, attack: 0.2 });
  kit.triggerHitStop(targetId, now, ultimate ? 0.055 : 0.044);
}

/** A hit on OMA from (`dx`, `dy`): ruler ticks jump off the struck side in the attacker's colour; she barely gives. */
export function takeHit(kit: FxKit, now: number, unitId: number, sx: number, sh: number, sy: number, dx: number, dy: number, attackerHex: number, heavy: boolean): void {
  const { ux, uy } = aimOf(dx, dy);
  kit.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.14 : 0.07, life: 0.24, attack: 0.2 });
  mark(kit, now, heavy ? 0.3 : 0.24, sx - ux * 0.55, sh, sy - uy * 0.55, heavy ? 0.85 : 0.65, attackerHex, MARK.dial, 1.2);
  kit.lights.burst(now, sx - ux * 0.5, sh, sy - uy * 0.5, attackerHex, 2.0, heavy ? 1.3 : 0.9, 0.24, 0.015, 2);
}

/** A kill of hers: the fallen target is stamped with her emblem and a tick, and the distance walked is ruled off. */
export function kill(kit: FxKit, now: number, vx: number, vy: number, teamHex: number): void {
  sheet(kit, now, 1.5, vx, vy, 1.7, teamHex, SHEET.seal, { ex0: 0, intensity: 1.3 });
  mark(kit, now + 0.1, 0.9, vx, 3.5, vy, 0.8, teamHex, MARK.emblem, 1.4);
  line(kit, now + 0.1, 0.7, vx - 1.6, vy + 2.0, vx + 1.6, vy + 2.0, 0.11, 0.55, teamHex, LINE.dimension, 1.0);
  kit.sparks.embers(now + 0.1, vx, vy, 1.5, OMA_CREAM, OMA_SKY, kit.scaledCount(10), 1.2, 0.3);
  kit.lights.burst(now, vx, 1.0, vy, OMA_SKY, 3.2, 1.6, 0.6, 0.03, 3);
}

/** Her death: the sheet under her is struck out; nothing bright lies on the fallen figure. */
export function death(kit: FxKit, now: number, sx: number, sy: number, teamHex: number): void {
  sheet(kit, now, 1.7, sx, sy, 1.6, teamHex, SHEET.seal, { ex0: 1, intensity: 0.95 });
  for (let i = 0; i < kit.scaledCount(8); i++) {
    const a = Math.random() * Math.PI * 2;
    kit.sparks.emit(now + 0.05, SparkKind.Ember, sx + Math.cos(a) * 1.3, 0.2, sy + Math.sin(a) * 1.3, Math.cos(a) * 0.6, 0.8 + Math.random(), Math.sin(a) * 0.6, i % 2 === 0 ? OMA_SKY : OMA_CREAM, 0.09, 1.2, 1.5);
  }
  kit.lights.burst(now, sx, 0.8, sy, teamHex, 2.8, 1.2, 0.5, 0.02, 3);
}
