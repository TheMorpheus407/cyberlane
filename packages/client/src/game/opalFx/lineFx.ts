// OPAL's line cast: "a symmetrical 180-degree opposite-arm line". During the wind-up one hairline is drawn out
// from her to both sides at once, along the aim and exactly against it; at the release the prism lance leaves
// along the aim and its faint twin stands behind her for a moment. The shot in flight is the lance itself with
// a ribbon back to where it left.
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { LILAC, LINE, mist, ovalFrame, PEARL, POOL } from "./pools.ts";

const CHEST = 1.3;

function hairline(fx: FxKit, now: number, life: number, c: CastShape, sign: 1 | -1, length: number, intensity: number): void {
  fx.emit(POOL.ribbon, now, life, c.ox + c.ux * 0.35 * sign, CHEST, c.oy + c.uy * 0.35 * sign, c.teamHex, LILAC, {
    sx0: 0.08,
    sy0: 1,
    sz0: length,
    ry: c.yaw + (sign < 0 ? Math.PI : 0),
    p1: -1,
    p2: intensity,
    p3: LINE.drawn,
    ex0: 0.3,
    ex1: 1,
  });
}

export function lineAnticipation(fx: FxKit, now: number, c: CastShape): void {
  const life = c.windup + 0.2;
  hairline(fx, now, life, c, 1, 2.6, 1.1);
  hairline(fx, now, life, c, -1, 2.6, 0.8);
  ovalFrame(fx, now, c.windup + 0.06, c.mx, c.mh, c.my, c.yaw, 0.5, 0.2, c.teamHex, { p1: -1, easePower: 1.4 });
  fx.lights.burst(now, c.mx, c.mh, c.my, PEARL, 2.0, 0.9, c.windup + 0.1, c.windup * 0.8, 2);
}

export function lineRelease(fx: FxKit, now: number, c: CastShape): void {
  fx.sparks.starFlare(now, c.mx, c.mh, c.my, 0xffffff, 0.8, 0.12, 2.0);
  fx.kick(c.unitId, -c.ux, -c.uy, 4, 100);
  // The twin behind her: same lance, pointing the other way, paler and brief.
  fx.emit(POOL.spear, now, 0.3, c.ox - c.ux * 0.5, CHEST, c.oy - c.uy * 0.5, c.teamHex, LILAC, {
    sx0: 0.26,
    sy0: 0.26,
    sz0: 0.8,
    sx1: 0.16,
    sy1: 0.16,
    sz1: 2.4,
    ry: c.yaw + Math.PI,
    p1: 0.1,
    p2: 0.75,
    ex0: 0.2,
    easePower: 3,
  });
  for (const [along, size, delay] of [
    [0.8, 0.62, 0],
    [1.7, 0.44, 0.04],
  ] as const) {
    ovalFrame(fx, now + delay, 0.36, c.ox + c.ux * along, CHEST, c.oy + c.uy * along, c.yaw, size * 0.5, size, c.teamHex);
  }
  mist(fx, now, c.mx + c.ux * 0.4, c.mh, c.my + c.uy * 0.4, c.ux * 3, c.uy * 3, 6, 0.2);
  fx.lights.burst(now, c.ox + c.ux * 1.2, 1.1, c.oy + c.uy * 1.2, PEARL, 2.6, 1.5, 0.3, 0.015, 3);
}

/** A shot in flight, every frame it is visible; `sx`/`sy` is where it was first seen. */
export function lineFlight(fx: FxKit, now: number, id: number, sx: number, sy: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number, shed: boolean): void {
  const yaw = Math.atan2(ux, uy);
  const lance = 1.9;
  fx.emit(POOL.spear, now, 0.1, x + ux * 0.45 - ux * lance, h, y + uy * 0.45 - uy * lance, teamHex, LILAC, {
    sx0: 0.34,
    sy0: 0.34,
    sz0: lance,
    ry: yaw,
    rz: now * 2.2,
    p1: 1,
    p2: 1.3,
    ex0: 0.3,
    tag: 2000 + id,
  });
  const trail = Math.min(7, Math.max(0.3, Math.hypot(x - sx, y - sy) - lance * 0.6));
  fx.emit(POOL.ribbon, now, 0.1, x - ux * (trail + lance * 0.6), h, y - uy * (trail + lance * 0.6), teamHex, LILAC, {
    sx0: 0.07,
    sy0: 1,
    sz0: trail,
    ry: yaw,
    p1: -1,
    p2: 0.9,
    p3: LINE.whole,
    ex0: 0.3,
    ex1: 1,
    tag: 2200 + id,
  });
  fx.lights.hold(now, 2000 + id, x, h, y, PEARL, 2.2, 1.2, 0.09, 2);
  if (shed) mist(fx, now, x - ux * 0.8, h, y - uy * 0.8, -ux * 0.6, -uy * 0.6, 1, 0.25, 0.6);
}
