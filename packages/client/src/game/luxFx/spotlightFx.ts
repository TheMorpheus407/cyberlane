// LUX's ground-area Program: a spotlight from above. Wind-up: the exact circle is marked on the road and an iris
// draws shut over it, as a lamp is stopped down. Release: the lamp snaps on: a cone of haze, the lit pool with
// its hairline at the Program's radius, dust rising through the light.
import { GLYPH, SHUTTER_CLOSES } from "./glyphShader.ts";
import { GROUND } from "./groundShader.ts";
import { LIGHT } from "./lightShader.ts";
import type { LuxCast, LuxKit } from "./draw.ts";
import { glitter, pipFlash, pipShutterAhead, sparkle } from "./marks.ts";
import { LUX_CHAMPAGNE, LUX_PEARL } from "./palette.ts";
import { RIBBON } from "./ribbonShader.ts";

/** Height of the lamp end of the cone, metres; its top fades out, so it may leave the frame. */
const CONE_HEIGHT = 6.5;

export function spotAnticipation(kit: LuxKit, now: number, c: LuxCast): void {
  const r = Math.max(1.2, c.radius);
  kit.emit("ground", now, c.windup + 0.06, c.ax, 0.09, c.ay, c.teamHex, LUX_CHAMPAGNE, {
    sx0: r,
    sy0: 1,
    sz0: r,
    p1: GROUND.pool,
    p2: 1.2,
    ex0: 1,
  });
  kit.emit("flatGlyphs", now, c.windup + 0.04, c.ax, 0.1, c.ay, c.teamHex, LUX_CHAMPAGNE, {
    sx0: r * 1.08,
    sy0: 1,
    sz0: r * 1.08,
    vry: 1.2,
    p1: GLYPH.shutter,
    p2: 1.1,
    p3: 1,
    ex0: SHUTTER_CLOSES,
    ex1: 0.6,
    ex2: 1,
  });
  // Her arm goes up and over; the stroke is on the Applicator.
  kit.trail(now, { unitId: c.unitId, socket: "applicator", variant: RIBBON.gloss, halfWidth: 0.08, record: c.windup + 0.12, fade: 0.26, window: 0.4, teamHex: c.teamHex, accentHex: LUX_CHAMPAGNE, intensity: 1.25 });
  kit.sparks.starFlare(now, c.mx, c.mh, c.my, LUX_PEARL, 0.4, c.windup + 0.04, 2.0);
  pipShutterAhead(kit, now, c.unitId, c.px, c.ph, c.pz, c.teamHex, c.windup);
}

export function spotRelease(kit: LuxKit, now: number, c: LuxCast): void {
  const r = Math.max(1.2, c.radius);
  kit.kick(c.unitId, c.ux, c.uy, 3.6, 100);
  kit.emit("cones", now, 0.75, c.ax, 0.02, c.ay, c.teamHex, LUX_CHAMPAGNE, {
    sx0: r * 0.97,
    sy0: CONE_HEIGHT,
    sz0: r * 0.97,
    p1: LIGHT.cone,
    p2: 1.6,
  });
  kit.emit("ground", now, 1.0, c.ax, 0.09, c.ay, c.teamHex, LUX_CHAMPAGNE, {
    sx0: r,
    sy0: 1,
    sz0: r,
    p1: GROUND.pool,
    p2: 1.35,
  });
  // The one perfect circle: a ring that lands on the radius.
  kit.emit("flatGlyphs", now, 0.42, c.ax, 0.11, c.ay, c.teamHex, LUX_CHAMPAGNE, {
    sx0: r * 0.45,
    sy0: 1,
    sz0: r * 0.45,
    sx1: r * 1.09,
    sz1: r * 1.09,
    p1: GLYPH.ring,
    p2: 1.6,
    ex1: 0.8,
    ex2: 1,
    easePower: 4,
  });
  sparkle(kit, now, c.ax, 0.4, c.ay, Math.min(1.6, r * 0.5), 0.16);
  pipFlash(kit, now, c.unitId, c.px, c.ph, c.pz, c.teamHex, true);
  glitter(kit, now, c.ax, 0.2, c.ay, 0, 1, 0, 10, 4.5, 1.0);
  kit.sparks.embers(now + 0.1, c.ax, c.ay, r * 0.8, LUX_PEARL, LUX_CHAMPAGNE, kit.scaledCount(12), 1.3, 0.2);
  kit.lights.burst(now, c.ax, 1.3, c.ay, LUX_PEARL, r * 1.3, 1.38, 0.6, 0.02, 4);
  kit.lights.burst(now, c.ax, 0.5, c.ay, LUX_PEARL, r * 0.9, 0.72, 0.9, 0.05, 3);
}
