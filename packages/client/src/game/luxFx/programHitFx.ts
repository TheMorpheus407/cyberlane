// Contact of one of LUX's Programs on one target: the picture is taken. A ring opens on the side the hit comes
// from with the sparkle in it and glitter is thrown past; a targeted shot stamps the lip print, and every target
// of the ultimate is framed by PIP's brackets. All of it stays small enough that the struck figure and its bar
// read through it.
import { GLYPH } from "./glyphShader.ts";
import type { LuxKit } from "./draw.ts";
import { aimOf } from "./draw.ts";
import { glitter, ringPop, sparkle } from "./marks.ts";
import { LUX_CHAMPAGNE, LUX_PEARL } from "./palette.ts";

interface HitLook {
  /** Radius the ring opens to, metres. */
  ring: number;
  life: number;
  glitter: number;
  speed: number;
  light: number;
}

const LOOKS: Record<string, HitLook> = {
  ultimate: { ring: 0.7, life: 0.3, glitter: 6, speed: 6.5, light: 1.1 },
  line: { ring: 1.1, life: 0.34, glitter: 18, speed: 11, light: 2.0 },
  cone: { ring: 0.8, life: 0.3, glitter: 9, speed: 7.5, light: 1.3 },
  circle: { ring: 0.8, life: 0.3, glitter: 9, speed: 7, light: 1.3 },
  target: { ring: 0.9, life: 0.32, glitter: 10, speed: 8, light: 1.5 },
};
const DEFAULT_LOOK: HitLook = { ring: 0.8, life: 0.3, glitter: 9, speed: 7.5, light: 1.2 };

export function programHit(kit: LuxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, shapeKind: string | undefined, ultimate: boolean): void {
  const look = ultimate ? LOOKS.ultimate : (LOOKS[shapeKind ?? ""] ?? DEFAULT_LOOK);
  const { ux, uy } = aimOf(dx, dy);
  const px = tx - ux * 0.3;
  const pz = ty - uy * 0.3;

  ringPop(kit, now, px, th, pz, teamHex, look.ring * 0.25, look.ring, look.life);
  sparkle(kit, now, px, th, pz, look.ring * 1.3);
  glitter(kit, now, tx, th, ty, ux, 0.3, uy, look.glitter, look.speed, 0.8);

  if (ultimate) {
    kit.emit("glyphs", now, 0.45, tx, th + 0.05, ty, teamHex, LUX_CHAMPAGNE, {
      billboard: true,
      sx0: 1.3,
      sx1: 0.85,
      p1: GLYPH.brackets,
      p2: 1.5,
      ex0: 1,
      easePower: 5,
    });
  } else if (shapeKind === "target") {
    kit.emit("glyphs", now, 0.6, tx + ux * 0.1, th + 0.6, ty + uy * 0.1, teamHex, LUX_CHAMPAGNE, {
      billboard: true,
      vy: 0.3,
      sx0: 0.6,
      sx1: 0.42,
      rz: -0.22,
      p1: GLYPH.lips,
      p2: 1.4,
      easePower: 4,
    });
  }

  kit.lights.burst(now, px, th, pz, LUX_PEARL, 2.6, look.light, look.life + 0.04, 0.015, 4);
  kit.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: ultimate ? 0.28 : 0.2, tilt: ultimate ? 0.2 : 0.15, life: 0.32, attack: 0.2 });
  kit.triggerHitStop(targetId, now, ultimate ? 0.055 : 0.044);
}
