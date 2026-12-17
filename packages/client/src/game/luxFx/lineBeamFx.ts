// LUX's line Program: the beam from her side-profile pose. Wind-up: three rings stand along the aim and draw
// tight like a lens finding focus, a hairline runs from the Applicator through them. Release: the rings fly open,
// PIP clicks. Flight: the beam grows with the server's shot, a ring rides its head; when the shot is gone the
// beam collapses onto its core.
import { GLYPH } from "./glyphShader.ts";
import { BEAM } from "./lightShader.ts";
import type { LuxCast, LuxKit } from "./draw.ts";
import { onSocket } from "./draw.ts";
import { glitter, pipFlash, pipShutterAhead, sparkle } from "./marks.ts";
import { LUX_CHAMPAGNE, LUX_PEARL } from "./palette.ts";
import { RIBBON } from "./ribbonShader.ts";

/** Distances of the focus rings from the Applicator's tip, metres. */
const FOCUS_RINGS = [0.9, 1.8, 2.7] as const;
/** Height a Program shot settles at after it leaves the muzzle, metres. */
const SHOT_HEIGHT = 1.12;

/** Height of the shot's line `d` metres from the tip: it leaves at the tip's height and settles within three metres. */
function lineHeight(c: LuxCast, d: number): number {
  return c.mh + (SHOT_HEIGHT - c.mh) * Math.min(1, d / 3);
}

export function lineAnticipation(kit: LuxKit, now: number, c: LuxCast): void {
  const reach = Math.max(4, c.length);
  FOCUS_RINGS.forEach((d, i) => {
    const born = now + (i * c.windup) / 5;
    kit.emit("glyphs", born, c.windup - (i * c.windup) / 5 + 0.04, c.mx + c.ux * d, lineHeight(c, d), c.my + c.uy * d, c.teamHex, LUX_CHAMPAGNE, {
      billboard: true,
      sx0: 0.62 - i * 0.06,
      sx1: 0.3 - i * 0.03,
      p1: GLYPH.ring,
      p2: 1.4,
      p3: 1,
      ex1: 1.3,
      easePower: 2,
    });
  });
  kit.emit("beams", now, c.windup + 0.03, 0, 0, 0, c.teamHex, LUX_CHAMPAGNE, {
    ...onSocket(c.unitId, "applicator", c.mx, c.mh, c.my),
    aimX: c.mx + c.ux * reach,
    aimY: SHOT_HEIGHT,
    aimZ: c.my + c.uy * reach,
    sx0: 0.05,
    sy0: 0.05,
    sz0: 1,
    p1: BEAM.lock,
    p2: 1.2,
    ex0: reach,
  });
  kit.trail(now, { unitId: c.unitId, socket: "applicator", variant: RIBBON.gloss, halfWidth: 0.07, record: c.windup, fade: 0.25, window: 0.35, teamHex: c.teamHex, accentHex: LUX_CHAMPAGNE, intensity: 1.2 });
  kit.sparks.starFlare(now, c.mx, c.mh, c.my, LUX_PEARL, 0.4, c.windup + 0.05, 2.0);
  pipShutterAhead(kit, now, c.unitId, c.px, c.ph, c.pz, c.teamHex, c.windup);
  kit.lights.burst(now, c.mx, c.mh, c.my, LUX_PEARL, 2.0, 0.6, c.windup + 0.1, c.windup * 0.8, 3);
}

export function lineRelease(kit: LuxKit, now: number, c: LuxCast): void {
  kit.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.14, tilt: 0.1, life: 0.26 });
  kit.kick(c.unitId, c.ux, c.uy, 4.2, 110);
  // The shot passes each ring a moment later than the last; each flies open as it does.
  FOCUS_RINGS.forEach((d, i) => {
    kit.emit("glyphs", now + i * 0.02, 0.3, c.mx + c.ux * d, lineHeight(c, d), c.my + c.uy * d, c.teamHex, LUX_CHAMPAGNE, {
      billboard: true,
      sx0: 0.3 - i * 0.03,
      sx1: 0.95 - i * 0.12,
      p1: GLYPH.ring,
      p2: 1.6,
      ex1: 1.2,
      easePower: 3.2,
    });
  });
  sparkle(kit, now, c.mx, c.mh, c.my, 0.9);
  pipFlash(kit, now, c.unitId, c.px, c.ph, c.pz, c.teamHex, true);
  glitter(kit, now, c.mx, c.mh, c.my, c.ux, 0.2, c.uy, 10, 9, 0.45);
  kit.lights.burst(now, c.mx + c.ux * 1.2, c.mh, c.my + c.uy * 1.2, LUX_PEARL, 2.6, 1.1, 0.28, 0.015, 4);
}

/** One frame of the shot in flight, from where it was first seen (`sx`, `sy`) to where it is. */
export function lineFlight(kit: LuxKit, now: number, projId: number, sx: number, sh: number, sy: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number, shed: boolean): void {
  const length = Math.hypot(x - sx, y - sy);
  if (length > 0.3) {
    kit.emit("beams", now, 0.1, sx, sh, sy, teamHex, LUX_CHAMPAGNE, {
      aimX: x,
      aimY: h,
      aimZ: y,
      sx0: 0.3,
      sy0: 0.3,
      sz0: 1,
      p1: BEAM.growing,
      p2: 1.3,
      ex0: length,
      tag: 5000 + (projId % 900),
    });
  }
  kit.emit("glyphs", now, 0.08, x, h, y, teamHex, LUX_CHAMPAGNE, {
    billboard: true,
    sx0: 0.36,
    p1: GLYPH.ring,
    p2: 1.7,
    p3: 1,
    ex1: 1.5,
    tag: 6000 + (projId % 900),
  });
  kit.lights.hold(now, 5000 + (projId % 900), x, h, y, LUX_PEARL, 2.2, 0.8, 0.09, 3);
  if (shed) glitter(kit, now, x, h, y, -ux, 0.1, -uy, 2, 2.5, 0.5);
}

/** The shot is gone (it hit, or ran out): what it drew collapses onto its core and leaves. */
export function lineEnd(kit: LuxKit, now: number, sx: number, sh: number, sy: number, x: number, h: number, y: number, teamHex: number): void {
  const length = Math.hypot(x - sx, y - sy);
  if (length < 0.6) return;
  kit.emit("beams", now, 0.3, sx, sh, sy, teamHex, LUX_CHAMPAGNE, {
    aimX: x,
    aimY: h,
    aimZ: y,
    sx0: 0.3,
    sy0: 0.3,
    sz0: 1,
    p1: BEAM.fading,
    p2: 1.3,
    ex0: length,
  });
}
