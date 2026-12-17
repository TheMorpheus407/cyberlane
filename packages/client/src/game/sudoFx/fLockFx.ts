// SUDO's F (`contact`): slim corner brackets close around the target, a coiled tether snaps from her tail to it
// and a cross-cut marks the hit. The target stays visible
// inside the lock: brackets are outlines, and the cross-cut thins where it crosses the body.
import type { CastShape } from "./castShape.ts";
import type { FxKit } from "./fxKit.ts";
import { CORE_WHITE, SUDO_APRICOT } from "./fxKit.ts";
import { STROKE } from "./strokeShader.ts";

/** The brackets stand upright and lean back toward the match camera. */
const BRACKET_LEAN = -0.5;
const BRACKET_HEIGHT = 1.05;

/** Key press to release: the brackets close in from outside the target's ring. */
export function fAnticipation(kit: FxKit, now: number, c: CastShape): void {
  kit.emit("cornerBrackets", now, c.windup + 0.04, c.ax, BRACKET_HEIGHT, c.ay, SUDO_APRICOT, c.teamHex, {
    sx0: 1.7,
    sy0: 1.7,
    sz0: 1,
    sx1: 1.0,
    sy1: 1.0,
    rx: BRACKET_LEAN,
    p1: 0,
    p2: 1.1,
    easePower: 2.4,
  });
  kit.lights.burst(now, c.ax, 1.0, c.ay, c.teamHex, 2.2, 0.9, c.windup + 0.1, c.windup * 0.8, 2);
}

export function fRelease(kit: FxKit, now: number, c: CastShape): void {
  kit.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, slide: 0.1, tilt: 0.12, life: 0.3, attack: 0.25 });
  kit.kick(c.unitId, c.ux, c.uy, 3.5, 100);
  const dx = c.ax - c.mx;
  const dz = c.ay - c.my;
  const dist = Math.max(0.6, Math.hypot(dx, dz));
  const yaw = Math.atan2(dx, dz);

  kit.emit("cornerBrackets", now, 0.5, c.ax, BRACKET_HEIGHT, c.ay, SUDO_APRICOT, c.teamHex, {
    sx0: 1.0,
    sy0: 1.0,
    sz0: 1,
    sx1: 1.12,
    sy1: 1.12,
    rx: BRACKET_LEAN,
    p1: 1,
    p2: 1.15,
  });

  for (const [twist, hex, life] of [
    [0, c.teamHex, 0.34],
    [Math.PI * 0.5, SUDO_APRICOT, 0.3],
  ] as const) {
    kit.emit("helices", now, life, c.mx, c.mh, c.my, hex, SUDO_APRICOT, {
      sx0: 0.7,
      sy0: 0.7,
      sz0: dist,
      ry: yaw,
      rz: twist,
      vrz: 6,
      p1: 6,
      p2: 1.1,
      p3: STROKE.sweep,
    });
  }
  kit.emit("lances", now, 0.26, c.mx, c.mh, c.my, c.teamHex, SUDO_APRICOT, {
    sx0: 0.5,
    sy0: 0.4,
    sz0: dist,
    ry: yaw,
    p1: 1,
    p2: 1.15,
  });

  // The cross-cut: two strokes through the target in the plane that faces the camera.
  const reach = 1.25;
  const diag = Math.SQRT1_2 * reach;
  for (const side of [1, -1] as const) {
    kit.emit("lances", now + 0.05, 0.3, c.ax - side * diag, BRACKET_HEIGHT - diag, c.ay, c.teamHex, SUDO_APRICOT, {
      sx0: 0.5,
      sy0: 0.5,
      sz0: reach * 2,
      rx: -Math.PI / 4,
      ry: (side * Math.PI) / 2,
      p1: 1,
      p2: 1.15,
    });
  }
  kit.sparks.starFlare(now, c.mx, c.mh, c.my, CORE_WHITE, 0.8, 0.12, 2.2);
  kit.lights.burst(now, c.ax, 1.0, c.ay, c.teamHex, 2.4, 1.6, 0.36, 0.015, 4);
}
