// The beats that recur through LUX's kit: PIP's shutter and flash, a ring that pops, the four-point sparkle, glitter.
// Abilities compose these, so a click looks like a click wherever it happens.
import { SparkKind } from "../sudoFx/sparks.ts";
import { GLYPH, SHUTTER_CLOSES, SHUTTER_OPENS } from "./glyphShader.ts";
import type { LuxKit } from "./draw.ts";
import { onSocket } from "./draw.ts";
import { LUX_CHAMPAGNE, LUX_GOLD, LUX_PEARL } from "./palette.ts";

/** Seconds an iris takes to close before its flash: the blades close, then the light. */
export const SHUTTER_LEAD = 0.07;

/** "Clip that.": a cross of light with a smaller one turned inside it. */
export function sparkle(kit: LuxKit, now: number, x: number, y: number, z: number, size: number, life = 0.14): void {
  kit.sparks.starFlare(now, x, y, z, LUX_PEARL, size, life, 2.3);
  kit.sparks.starFlare(now, x, y, z, LUX_CHAMPAGNE, size * 0.5, life * 0.8, 1.8);
}

/** A thin perfect ring facing the camera that opens from `from` to `to` metres radius. */
export function ringPop(kit: LuxKit, now: number, x: number, y: number, z: number, teamHex: number, from: number, to: number, life: number): void {
  kit.emit("glyphs", now, life, x, y, z, teamHex, LUX_CHAMPAGNE, {
    billboard: true,
    sx0: from,
    sx1: to,
    p1: GLYPH.ring,
    p2: 1.5,
    ex1: 1.3,
    easePower: 3.2,
  });
}

/** PIP's iris, closing ahead of a release that is `closeIn` seconds away; it is shut when the flash comes. */
export function pipShutter(kit: LuxKit, now: number, unitId: number, px: number, ph: number, pz: number, teamHex: number, closeIn: number): void {
  // The shutter glyph closes over the first 55 % of its life.
  kit.emit("glyphs", now, Math.max(0.06, closeIn / 0.55), 0, 0, 0, teamHex, LUX_CHAMPAGNE, {
    ...onSocket(unitId, "pip", px, ph, pz),
    billboard: true,
    sx0: 0.26,
    p1: GLYPH.shutter,
    p2: 1.6,
    ex0: SHUTTER_CLOSES,
    ex1: 1.6,
  });
}

/** The same, for a cast: asked for at the key press, it starts `SHUTTER_LEAD` before the release `releaseIn` away. */
export function pipShutterAhead(kit: LuxKit, now: number, unitId: number, px: number, ph: number, pz: number, teamHex: number, releaseIn: number): void {
  const lead = Math.min(releaseIn, SHUTTER_LEAD);
  kit.schedule(now + releaseIn - lead, (at) => pipShutter(kit, at, unitId, px, ph, pz, teamHex, lead));
}

/**
 * PIP's flash, on the frame of the release it belongs to (she fires, PIP strobes in sync): the light, and the
 * iris opening again. With `strong` the flash is larger and reaches the road around her.
 */
export function pipFlash(kit: LuxKit, now: number, unitId: number, px: number, ph: number, pz: number, teamHex: number, strong: boolean): void {
  kit.sparks.starFlare(now, px, ph, pz, LUX_PEARL, strong ? 0.7 : 0.45, 0.1, 2.4);
  kit.lights.burst(now, px, ph, pz, LUX_PEARL, strong ? 2.0 : 1.5, strong ? 0.9 : 0.55, 0.14, 0.01, 3);
  const size = strong ? 0.3 : 0.24;
  kit.emit("glyphs", now, 0.18, 0, 0, 0, teamHex, LUX_CHAMPAGNE, {
    ...onSocket(unitId, "pip", px, ph, pz),
    billboard: true,
    sx0: size,
    sx1: size * 1.15,
    p1: GLYPH.shutter,
    p2: 1.6,
    ex0: SHUTTER_OPENS,
    ex1: 1.6,
  });
}

/** A shutter click somewhere in the world (on a target, on a victim): iris, then the sparkle. */
export function shutterClick(kit: LuxKit, now: number, x: number, y: number, z: number, teamHex: number, size: number): void {
  kit.emit("glyphs", now, 0.22, x, y, z, teamHex, LUX_CHAMPAGNE, {
    billboard: true,
    sx0: size,
    sx1: size * 0.9,
    p1: GLYPH.shutter,
    p2: 1.5,
    ex0: SHUTTER_CLOSES,
    ex1: 1.2,
  });
  kit.schedule(now + SHUTTER_LEAD, (at) => sparkle(kit, at, x, y, z, size * 1.5));
}

/** Glitter thrown along a direction: pearl and gold flakes, a few streaks. */
export function glitter(kit: LuxKit, now: number, x: number, y: number, z: number, dx: number, dy: number, dz: number, count: number, speed: number, spread = 0.7): void {
  for (let i = 0; i < kit.scaledCount(count); i++) {
    const vx = dx + (Math.random() - 0.5) * 2 * spread;
    const vy = dy + (Math.random() - 0.3) * 1.4 * spread;
    const vz = dz + (Math.random() - 0.5) * 2 * spread;
    const l = Math.hypot(vx, vy, vz) || 1;
    const v = speed * (0.45 + Math.random() * 0.8);
    const flake = i % 3 !== 0;
    kit.sparks.emit(
      now,
      flake ? SparkKind.Diamond : SparkKind.Streak,
      x + (Math.random() - 0.5) * 0.16,
      y + (Math.random() - 0.5) * 0.14,
      z + (Math.random() - 0.5) * 0.16,
      (vx / l) * v,
      (vy / l) * v,
      (vz / l) * v,
      i % 4 === 0 ? LUX_PEARL : i % 4 === 1 ? LUX_GOLD : LUX_CHAMPAGNE,
      flake ? 0.045 + Math.random() * 0.045 : 0.05 + Math.random() * 0.04,
      flake ? 0.34 + Math.random() * 0.26 : 0.2 + Math.random() * 0.14,
      1.7,
      { gravity: flake ? 3.2 : 6, drag: flake ? 3.2 : 2.4 },
    );
  }
}
