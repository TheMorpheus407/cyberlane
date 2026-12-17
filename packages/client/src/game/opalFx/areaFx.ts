// OPAL's cone and ground-area casts. Cone: "a constant-velocity robotic mist sweep": one narrow blade of mist
// stands on the cone's left edge through the wind-up and then crosses to the right edge at an even speed.
// Ground area: "a motionless vertical atomiser drop": a plumb hairline and one drop fall onto the aim point,
// and where the drop lands a pool of mist opens inside a clean rim of the area's true radius.
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { BLADE_HALF_ANGLE, GROUND, LILAC, LINE, mist, PEARL, POOL } from "./pools.ts";

const SWEEP_SECONDS = 0.36;
const CONE_HEIGHT = 1.05;

function coneHalf(c: CastShape): number {
  return Math.max(0.2, (c.angleDeg * Math.PI) / 360);
}

export function coneAnticipation(fx: FxKit, now: number, c: CastShape): void {
  const half = coneHalf(c);
  fx.emit(POOL.blade, now, c.windup + 0.05, c.ox, CONE_HEIGHT, c.oy, c.teamHex, LILAC, {
    sx0: c.radius * 0.6,
    sy0: 1,
    sz0: c.radius * 0.6,
    sx1: c.radius,
    sz1: c.radius,
    ry: c.yaw - half + BLADE_HALF_ANGLE,
    p2: 0.7,
    ex1: 0.6,
    easePower: 2,
  });
  fx.lights.burst(now, c.mx, c.mh, c.my, PEARL, 2.0, 0.8, c.windup + 0.1, c.windup * 0.8, 2);
}

export function coneRelease(fx: FxKit, now: number, c: CastShape): void {
  const half = coneHalf(c);
  const span = Math.max(0.1, half * 2 - BLADE_HALF_ANGLE * 2);
  fx.emit(POOL.blade, now, SWEEP_SECONDS, c.ox, CONE_HEIGHT, c.oy, c.teamHex, LILAC, {
    sx0: c.radius,
    sy0: 1,
    sz0: c.radius,
    ry: c.yaw - half + BLADE_HALF_ANGLE,
    // The pooled mesh turns linearly with time: the sweep has no ease, as her sheet asks.
    vry: span / SWEEP_SECONDS,
    p2: 1.9,
    ex1: 0.6,
  });
  // A paler blade follows at the same speed, so the sweep has a body and still no ease.
  fx.emit(POOL.blade, now + 0.05, SWEEP_SECONDS, c.ox, CONE_HEIGHT - 0.25, c.oy, c.teamHex, LILAC, {
    sx0: c.radius * 0.92,
    sy0: 1,
    sz0: c.radius * 0.92,
    ry: c.yaw - half + BLADE_HALF_ANGLE,
    vry: span / SWEEP_SECONDS,
    p2: 1.0,
    ex1: 0.3,
  });
  // Mist is left where the blade has passed, in four even steps.
  for (let i = 0; i < 4; i++) {
    const t = (i + 0.5) / 4;
    const a = c.yaw - half + BLADE_HALF_ANGLE + span * t;
    fx.schedule(now + SWEEP_SECONDS * t, (at) => {
      const r = c.radius * 0.7;
      mist(fx, at, c.ox + Math.sin(a) * r, CONE_HEIGHT, c.oy + Math.cos(a) * r, Math.sin(a) * 1.5, Math.cos(a) * 1.5, 7, c.radius * 0.5, 0.9);
      fx.lights.burst(at, c.ox + Math.sin(a) * r, 0.8, c.oy + Math.cos(a) * r, PEARL, 2.2, 0.9, 0.25, 0.02, 2);
    });
  }
  fx.kick(c.unitId, c.ux, c.uy, 3, 110);
}

export function circleAnticipation(fx: FxKit, now: number, c: CastShape): void {
  const from = Math.max(2.2, c.mh + 0.9);
  // The plumb line from above the aim point down to the road: a ribbon stood on end, drawn from the top.
  fx.emit(POOL.ribbon, now, c.windup + 0.1, c.ax, from, c.ay, c.teamHex, LILAC, {
    sx0: 0.035,
    sy0: 1,
    sz0: from,
    rx: Math.PI / 2,
    p1: -1,
    p2: 1.0,
    p3: LINE.drawn,
    ex0: 0.3,
    ex1: 1,
  });
  // One drop that lands exactly when the wind-up ends.
  const w = Math.max(0.05, c.windup);
  fx.sparks.emit(now, SparkKind.Diamond, c.ax, from, c.ay, 0, 0, 0, PEARL, 0.16, w, 2.0, { gravity: (2 * from) / (w * w), drag: 0, vRot: 3 });
  fx.emit(POOL.ground, now, c.windup + 0.12, c.ax, 0.09, c.ay, c.teamHex, LILAC, {
    sx0: c.radius,
    sy0: 1,
    sz0: c.radius,
    p1: GROUND.mist,
    p2: 0.7,
    ex1: 0,
  });
  fx.lights.burst(now, c.ax, 1.6, c.ay, PEARL, 2.2, 0.8, c.windup, c.windup * 0.9, 2);
}

export function circleRelease(fx: FxKit, now: number, c: CastShape): void {
  fx.emit(POOL.ground, now, 1.0, c.ax, 0.092, c.ay, c.teamHex, LILAC, {
    sx0: c.radius * 0.5,
    sy0: 1,
    sz0: c.radius * 0.5,
    sx1: c.radius,
    sz1: c.radius,
    p1: GROUND.mist,
    p2: 1.25,
    ex1: 1,
    easePower: 4,
  });
  // The splash: a short crown of seams round the landing point, closing again.
  for (let i = 0; i < 5; i++) {
    const a = (i / 5) * Math.PI * 2 + 0.3;
    fx.emit(POOL.seam, now, 0.4, c.ax + Math.sin(a) * 0.35, 0.06, c.ay + Math.cos(a) * 0.35, c.teamHex, LILAC, {
      sx0: 0.03,
      sy0: 0.5,
      sz0: 1,
      sy1: 1.1,
      ry: a,
      rx: 0.5,
      p1: -1,
      p2: 1.2,
      p3: LINE.closing,
      ex1: 1,
    });
  }
  fx.sparks.starFlare(now, c.ax, 0.3, c.ay, 0xffffff, 0.8, 0.12, 2.0);
  mist(fx, now, c.ax, 0.5, c.ay, 0, 0, 12, c.radius * 1.4, 1.1);
  fx.lights.burst(now, c.ax, 0.6, c.ay, PEARL, Math.max(2.6, c.radius * 1.2), 1.8, 0.5, 0.015, 4);
  fx.kick(c.unitId, 0, 1, 3.5, 110);
}
