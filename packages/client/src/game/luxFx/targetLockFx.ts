// LUX's targeted Program: PIP frames the target, the Applicator locks on it dead straight. Wind-up: viewfinder
// brackets close in on the target, a hairline holds from the Applicator's tip to it. Release: the brackets lock
// gold, the shot runs down the hairline, the shutter clicks on the target.
import { GLYPH } from "./glyphShader.ts";
import { BEAM } from "./lightShader.ts";
import type { LuxCast, LuxKit } from "./draw.ts";
import { onSocket } from "./draw.ts";
import { pipFlash, pipShutterAhead, shutterClick, sparkle } from "./marks.ts";
import { LUX_CHAMPAGNE, LUX_PEARL } from "./palette.ts";

/** Height on a target the frame and the lock are centred on, metres. */
const CHEST = 1.15;

export function targetAnticipation(kit: LuxKit, now: number, c: LuxCast): void {
  kit.emit("glyphs", now, c.windup + 0.03, c.ax, CHEST, c.ay, c.teamHex, LUX_CHAMPAGNE, {
    billboard: true,
    sx0: 1.7,
    sx1: 1.0,
    p1: GLYPH.brackets,
    p2: 1.5,
    p3: 1,
    easePower: 2.4,
  });
  kit.emit("beams", now, c.windup + 0.03, 0, 0, 0, c.teamHex, LUX_CHAMPAGNE, {
    ...onSocket(c.unitId, "applicator", c.mx, c.mh, c.my),
    aimX: c.ax,
    aimY: CHEST,
    aimZ: c.ay,
    sx0: 0.05,
    sy0: 0.05,
    sz0: 1,
    p1: BEAM.lock,
    p2: 1.3,
    ex0: Math.hypot(c.ax - c.ox, c.ay - c.oy),
  });
  // PIP's ring light comes up while it frames.
  kit.emit("glyphs", now, c.windup + 0.03, 0, 0, 0, c.teamHex, LUX_CHAMPAGNE, {
    ...onSocket(c.unitId, "pip", c.px, c.ph, c.pz),
    billboard: true,
    sx0: 0.16,
    sx1: 0.26,
    p1: GLYPH.ring,
    p2: 1.7,
    p3: 1,
    ex1: 1.8,
    ex3: 1,
  });
  kit.lights.burst(now, c.px, c.ph, c.pz, c.teamHex, 1.8, 0.54, c.windup + 0.1, c.windup * 0.8, 2);
  pipShutterAhead(kit, now, c.unitId, c.px, c.ph, c.pz, c.teamHex, c.windup);
}

export function targetRelease(kit: LuxKit, now: number, c: LuxCast): void {
  kit.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.08, tilt: 0.06, life: 0.2 });
  kit.kick(c.unitId, c.ux, c.uy, 3.4, 100);
  kit.emit("glyphs", now, 0.42, c.ax, CHEST, c.ay, c.teamHex, LUX_CHAMPAGNE, {
    billboard: true,
    sx0: 1.0,
    sx1: 0.9,
    p1: GLYPH.brackets,
    p2: 1.7,
    ex0: 1,
    easePower: 4,
  });
  kit.emit("beams", now, 0.3, 0, 0, 0, c.teamHex, LUX_CHAMPAGNE, {
    ...onSocket(c.unitId, "applicator", c.mx, c.mh, c.my),
    aimX: c.ax,
    aimY: CHEST,
    aimZ: c.ay,
    sx0: 0.15,
    sy0: 0.15,
    sz0: 1,
    p1: BEAM.shot,
    p2: 1.4,
    ex0: Math.hypot(c.ax - c.ox, c.ay - c.oy),
  });
  sparkle(kit, now, c.mx, c.mh, c.my, 0.6);
  pipFlash(kit, now, c.unitId, c.px, c.ph, c.pz, c.teamHex, true);
  shutterClick(kit, now + 0.03, c.ax, CHEST, c.ay, c.teamHex, 0.75);
  kit.lights.burst(now, c.ax, CHEST, c.ay, LUX_PEARL, 2.6, 1.02, 0.3, 0.03, 4);
}
