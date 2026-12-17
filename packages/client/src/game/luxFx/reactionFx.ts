// What happens to LUX rather than what she casts: taking a hit, scoring a kill, dying. In all three the figure
// concerned stays the easiest thing to find: glitter is knocked off her on the struck side, the kill is sealed
// with the GLOSS lip print on the road under a framed click, and her death is the feed being cut: the iris
// closes dark under her and her crown falls.
import { GLYPH, SHUTTER_CLOSES } from "./glyphShader.ts";
import { LIGHT } from "./lightShader.ts";
import type { LuxKit } from "./draw.ts";
import { aimOf } from "./draw.ts";
import { glitter, ringPop, shutterClick, sparkle } from "./marks.ts";
import { LUX_CHAMPAGNE, LUX_CUT_RED, LUX_GOLD, LUX_PEARL } from "./palette.ts";

/**
 * A hit on LUX from direction (`dx`, `dy`) (attacker to her): a ring in the attacker's colour opens on the struck
 * side and her own glitter flies off past her.
 */
export function takeHit(kit: LuxKit, now: number, unitId: number, sx: number, sh: number, sy: number, dx: number, dy: number, attackerHex: number, heavy: boolean): void {
  const { ux, uy } = aimOf(dx, dy);
  kit.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.18 : 0.1, tilt: heavy ? 0.1 : 0.05, life: 0.26, attack: 0.2 });
  const ix = sx - ux * 0.55;
  const iy = sy - uy * 0.55;
  ringPop(kit, now, ix, sh, iy, attackerHex, 0.16, heavy ? 0.7 : 0.5, 0.24);
  kit.sparks.starFlare(now, ix, sh, iy, LUX_PEARL, heavy ? 0.8 : 0.55, 0.1, 2.1);
  glitter(kit, now, sx, sh, sy, ux, 0.35, uy, heavy ? 12 : 7, 6.5, 0.8);
  kit.lights.burst(now, ix, sh, iy, attackerHex, 2.0, heavy ? 0.78 : 0.6, 0.26, 0.015, 3);
}

/** A kill by LUX at the victim's place: "Clip that." The frame snaps on, the shutter clicks, the lip print seals the road. */
export function kill(kit: LuxKit, now: number, vx: number, vy: number, teamHex: number): void {
  kit.emit("glyphs", now, 0.55, vx, 1.2, vy, teamHex, LUX_CHAMPAGNE, {
    billboard: true,
    sx0: 1.9,
    sx1: 1.15,
    p1: GLYPH.brackets,
    p2: 1.7,
    ex0: 1,
    easePower: 5,
  });
  shutterClick(kit, now + 0.08, vx, 1.2, vy, teamHex, 0.9);
  kit.emit("flatGlyphs", now + 0.12, 1.7, vx, 0.1, vy + 0.2, teamHex, LUX_GOLD, {
    sx0: 1.5,
    sy0: 1,
    sz0: 1.5,
    sx1: 1.25,
    sz1: 1.25,
    ry: Math.PI - 0.22,
    p1: GLYPH.lips,
    p2: 1.35,
    ex2: 1,
    easePower: 6,
  });
  kit.emit("flatGlyphs", now + 0.12, 1.5, vx, 0.095, vy + 0.2, teamHex, LUX_CHAMPAGNE, {
    sx0: 1.4,
    sy0: 1,
    sz0: 1.4,
    sx1: 2.0,
    sz1: 2.0,
    p1: GLYPH.ring,
    p2: 1.5,
    ex1: 0.9,
    ex2: 1,
    easePower: 5,
  });
  kit.emit("cones", now + 0.12, 0.9, vx, 0.02, vy, teamHex, LUX_CHAMPAGNE, { sx0: 1.1, sy0: 7, sz0: 1.1, p1: LIGHT.cone, p2: 1.4 });
  kit.sparks.embers(now + 0.15, vx, vy, 1.6, LUX_GOLD, LUX_PEARL, kit.scaledCount(14), 1.5, 0.22);
  kit.lights.burst(now + 0.12, vx, 1.5, vy, LUX_PEARL, 2.8, 1.2, 0.8, 0.015, 4);
}

/** LUX falls: "Cut the feed." The iris shuts dark around her, a broken ring in the cut colour, her crown tumbles down. */
export function death(kit: LuxKit, now: number, sx: number, sy: number, teamHex: number): void {
  const r = 2.1;
  kit.emit("flatGlyphs", now, 1.5, sx, 0.1, sy, teamHex, LUX_CHAMPAGNE, {
    sx0: r,
    sy0: 1,
    sz0: r,
    vry: 0.5,
    p1: GLYPH.shutter,
    p2: 0.9,
    ex0: SHUTTER_CLOSES,
    ex1: 0.8,
    ex2: 1,
    ex3: 0.55,
  });
  kit.emit("flatGlyphs", now, 1.3, sx, 0.095, sy, LUX_CUT_RED, LUX_CUT_RED, {
    sx0: r * 1.02,
    sy0: 1,
    sz0: r * 1.02,
    sx1: r * 1.12,
    sz1: r * 1.12,
    p1: GLYPH.ring,
    p2: 1.1,
    ex0: 0.7,
    ex1: 0.9,
    ex2: 1,
    ex3: 1,
  });
  // The crown: it leaves her head, tumbles and goes out before it lands.
  kit.emit("flatGlyphs", now, 0.8, sx, 2.1, sy, teamHex, LUX_CHAMPAGNE, {
    vy: -1.9,
    vx: 0.5,
    sx0: 0.45,
    sy0: 1,
    sz0: 0.45,
    sx1: 0.4,
    sz1: 0.4,
    vrx: 5.5,
    vrz: 2.0,
    p1: GLYPH.ring,
    p2: 1.2,
    ex1: 2.2,
    ex3: 1,
  });
  kit.sparks.starFlare(now, sx, 1.4, sy, LUX_CUT_RED, 1.0, 0.12, 2.0);
  glitter(kit, now, sx, 1.2, sy, 0, 0.8, 0, 16, 5.5, 1.2);
  kit.sparks.embers(now + 0.2, sx, sy, r, LUX_PEARL, LUX_CUT_RED, kit.scaledCount(10), 1.4, 0.24);
  kit.lights.burst(now, sx, 1.0, sy, LUX_CUT_RED, 2.6, 0.72, 0.9, 0.02, 4);
}

/** Re-entry: "Chat, we're live." Her ring light comes back on above her as she arrives. */
export function reentry(kit: LuxKit, now: number, x: number, y: number, teamHex: number): void {
  kit.emit("flatGlyphs", now + 0.1, 0.9, x, 2.15, y, teamHex, LUX_CHAMPAGNE, {
    sx0: 0.15,
    sy0: 1,
    sz0: 0.15,
    sx1: 0.5,
    sz1: 0.5,
    p1: GLYPH.ring,
    p2: 1.8,
    ex1: 2.2,
    ex3: 1,
    easePower: 4,
  });
  kit.schedule(now + 0.1, (at) => sparkle(kit, at, x, 2.15, y, 0.8));
}
