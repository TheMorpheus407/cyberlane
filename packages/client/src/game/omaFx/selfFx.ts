// What OMA casts on herself (`docs/characters/oma.md`): the servo-boot glide along a measuring tape for dashes, and
// the upright two-hand cane plant that radiates a blueprint ring for self casts. The ultimate is the same plant
// drawn as a full plan: her emblem over her head, a second knitted row, dimension lines running out to the rim.
import type * as THREE from "three";
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { line, mark, OMA_BRASS, OMA_CREAM, OMA_SKY, sheet, standingLine } from "./draft.ts";
import { LINE, MARK, SHEET } from "./shaders.ts";

/** How long the tape lies on the road after the wind-up; the glide itself takes about a tenth of a second. */
const TAPE_HOLD = 0.5;

export function glideLaunch(kit: FxKit, now: number, c: CastShape, dashLength: number, sourceRoot: THREE.Object3D | null): void {
  const life = c.windup + TAPE_HOLD;
  kit.motion.push(c.unitId, now + c.windup, { dirX: c.ux, dirZ: c.uy, tilt: 0.16, life: 0.34, attack: 0.2 });
  kit.kick(c.unitId, c.ux, c.uy, 3.5, 100);
  const half = dashLength * 0.5;
  sheet(kit, now, life / 0.7, c.ox + c.ux * half, c.oy + c.uy * half, half, c.teamHex, SHEET.tape, { yaw: c.yaw, halfWidth: 0.55, intensity: 1.1 });
  kit.ghosts.capture(now, sourceRoot, c.teamHex, OMA_SKY, life, 1.4);
  kit.lights.burst(now, c.ox, 0.6, c.oy, OMA_SKY, 2.2, 1.0, life, 0.02, 2);
}

export function glidePeak(kit: FxKit, now: number, c: CastShape): void {
  mark(kit, now, 0.28, c.ox, 0.35, c.oy, 0.95, c.teamHex, MARK.dial, 1.2);
  for (let i = 0; i < kit.scaledCount(8); i++) {
    const side = (Math.random() - 0.5) * 1.6;
    const speed = 3 + Math.random() * 3;
    kit.sparks.emit(now, SparkKind.Streak, c.ox, 0.12, c.oy, (-c.ux + c.uy * side) * speed, 0.6 + Math.random() * 1.2, (-c.uy - c.ux * side) * speed, i % 2 === 0 ? OMA_BRASS : OMA_CREAM, 0.08, 0.24 + Math.random() * 0.12, 1.8);
  }
}

/** A frame at glide speed: light under the boots and a servo spark now and then. */
export function glideFrame(kit: FxKit, now: number, unitId: number, x: number, y: number, ux: number, uy: number, teamHex: number, emit: boolean): void {
  kit.lights.hold(now, 7200 + unitId, x, 0.4, y, teamHex, 2.4, 1.2, 0.09, 2);
  if (emit) kit.sparks.emit(now, SparkKind.Streak, x - ux * 0.3, 0.1, y - uy * 0.3, -ux * 2.5, 0.8 + Math.random(), -uy * 2.5, OMA_BRASS, 0.07, 0.2, 1.7);
}

/** Self cast, key press: the level stands beside her while the cane comes upright. */
export function plantAnticipation(kit: FxKit, now: number, c: CastShape, ultimate: boolean): void {
  mark(kit, now, c.windup + 0.1, c.ox + 1.2, 1.4, c.oy, ultimate ? 0.8 : 0.6, c.teamHex, MARK.level);
  standingLine(kit, now, c.windup + 0.12, c.mx, c.my, 0.05, ultimate ? 3.2 : 2.2, 0.5, c.teamHex, LINE.sight, 1.0);
  kit.lights.burst(now, c.ox, 1.2, c.oy, OMA_SKY, ultimate ? 3.2 : 2.4, ultimate ? 1.3 : 0.9, c.windup + 0.12, c.windup * 0.85, 3);
}

/** Self cast, release: the ferrule lands and the plan is on the road at the exact radius. */
export function plantRelease(kit: FxKit, now: number, c: CastShape, ultimate: boolean): void {
  const R = Math.max(2.8, c.radius || 3);
  kit.kick(c.unitId, 0, 1, ultimate ? 7 : 5, ultimate ? 150 : 110);
  sheet(kit, now, ultimate ? 2.0 : 1.2, c.ox, c.oy, R, c.teamHex, SHEET.plan, { flag: ultimate ? 1 : 0, intensity: ultimate ? 1.35 : 1.15 });
  mark(kit, now, 0.3, c.mx, 0.3, c.my, 1.0, c.teamHex, MARK.dial, 1.3);

  const rays = ultimate ? 8 : 4;
  for (let i = 0; i < rays; i++) {
    const a = (i / rays) * Math.PI * 2 + Math.PI / rays;
    const sx = Math.sin(a);
    const sz = Math.cos(a);
    line(kit, now + 0.05 + i * 0.012, ultimate ? 0.8 : 0.5, c.ox + sx * R * 0.45, c.oy + sz * R * 0.45, c.ox + sx * R * 0.96, c.oy + sz * R * 0.96, 0.11, 0.55, c.teamHex, LINE.dimension, 1.05);
  }
  if (ultimate) {
    mark(kit, now, 1.15, c.ox, 4.0, c.oy, 1.1, c.teamHex, MARK.emblem, 1.4);
    standingLine(kit, now, 0.5, c.mx, c.my, 0.05, 5.5, 0.8, c.teamHex, LINE.sight, 1.4);
    kit.sparks.embers(now + 0.1, c.ox, c.oy, R, OMA_SKY, OMA_CREAM, kit.scaledCount(16), 1.4, 0.3);
  }
  for (let i = 0; i < kit.scaledCount(ultimate ? 14 : 8); i++) {
    const a = Math.random() * Math.PI * 2;
    kit.sparks.emit(now + 0.04, SparkKind.Streak, c.ox + Math.cos(a) * R, 0.15, c.oy + Math.sin(a) * R, Math.cos(a) * 1.2, 3 + Math.random() * 3, Math.sin(a) * 1.2, i % 2 === 0 ? OMA_BRASS : OMA_CREAM, 0.09, 0.32 + Math.random() * 0.2, 1.8, { gravity: 9 });
  }
  kit.sparks.starFlare(now, c.mx, 0.25, c.my, OMA_CREAM, ultimate ? 1.0 : 0.6, 0.14, 2.4);
  kit.lights.burst(now, c.ox, 1.2, c.oy, c.teamHex, ultimate ? 4.2 : 3.0, ultimate ? 2.2 : 1.6, ultimate ? 0.7 : 0.45, 0.015, 4);
  kit.lights.burst(now + 0.08, c.ox, 0.5, c.oy, OMA_SKY, R, ultimate ? 1.3 : 0.9, ultimate ? 0.9 : 0.5, 0.05, 3);
}
