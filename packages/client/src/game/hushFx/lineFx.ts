// HUSH's line casts: both hands braced along the forearm, then a procession of slabs that rises out of the road
// one after the other along the lane and sinks again. A shot that flies is a block of stone that leaves a row of
// gates standing behind it.
import type { FxKit } from "../sudoFx/fxKit.ts";
import type { CastShape } from "../sudoFx/castShape.ts";
import { procession, yawAlong } from "./layout.ts";
import { HUSH_BONE, HUSH_CANDLE, PLATE, SLAB } from "./palette.ts";
import { candleLight, chips, embers, slab, standing } from "./shapes.ts";

/** Seconds between two slabs of the procession rising. */
const RISE_STEP = 0.022;
const GATE_EVERY = 0.15;

function lane(fx: FxKit, now: number, c: CastShape, life: number, intensity: number): void {
  const len = Math.max(1.5, c.length);
  fx.emit("hushPlates", now, life, c.ox + c.ux * len * 0.5, 0.088, c.oy + c.uy * len * 0.5, c.teamHex, HUSH_BONE, {
    sx0: Math.max(0.5, c.width),
    sy0: 1,
    sz0: len,
    ry: c.yaw,
    p1: PLATE.lane,
    p2: intensity,
    ex0: 5,
  });
}

/** Key press to release: the lane is drawn at its exact size and a brace closes on the emitter. */
export function lineAnticipation(fx: FxKit, now: number, c: CastShape): void {
  lane(fx, now, c, c.windup + 0.1, 0.9);
  standing(fx, now, c.windup + 0.04, c.mx, c.mh - 0.45, c.my, 1.1, 0.9, c.yaw, c.teamHex, 0.62, { p1: SLAB.frame, ex0: 0.08, easePower: 2 });
  fx.lights.burst(now, c.mx, c.mh, c.my, HUSH_CANDLE, 2.2, 0.9, c.windup + 0.1, c.windup * 0.8, 2);
  fx.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.04, tilt: 0.025, life: c.windup + 0.08, attack: 0.85 });
}

export function lineRelease(fx: FxKit, now: number, c: CastShape): void {
  const len = Math.max(1.5, c.length);
  const width = Math.max(0.5, c.width);
  fx.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.07, tilt: 0.04, life: 0.4, attack: 0.14 });
  fx.kick(c.unitId, -c.ux, -c.uy, 3.6, 110);
  lane(fx, now, c, 0.7, 1.25);

  // The seal at the emitter, and the stroke of the forearm behind it.
  standing(fx, now, 0.34, c.mx + c.ux * 0.3, c.mh - 0.95, c.my + c.uy * 0.3, 0.8, 1.9, c.yaw, c.teamHex, 1.12, { p1: SLAB.frame, ex0: 0.1, ex3: 1, easePower: 3.5 });
  fx.emit("hushPanels", now, 0.36, c.mx - c.ux * 0.7, c.mh - 0.25, c.my - c.uy * 0.7, c.teamHex, HUSH_BONE, { sx0: 1.7, sy0: 0.8, sz0: 1, ry: yawAlong(c.ux, c.uy), p1: SLAB.steps, p2: 1.2, ex0: 5 });

  // The procession: slabs across the lane, alternately waist and chest high; over a body they open up (the shader's window).
  procession(len).forEach((d, i) => {
    fx.schedule(now + i * RISE_STEP, (at) => {
      const tall = i % 2 === 0 ? 1.15 : 0.8;
      slab(fx, at, 0.42, c.ox + c.ux * d, 0.02, c.oy + c.uy * d, width * 0.92, tall, 0.5, c.yaw, c.teamHex, { sy0: 0.06, sy1: tall, easePower: 4, ex3: 1, p2: 1.2 });
    });
  });
  candleLight(fx, now, c.mx, c.mh, c.my, 3.0, 1.8, 0.36, 0.012, 4);
  candleLight(fx, now + 0.08, c.ox + c.ux * len * 0.6, 0.7, c.oy + c.uy * len * 0.6, 3.2, 1.2, 0.4, 0.05, 2);
  chips(fx, now, c.mx, c.mh, c.my, c.ux, c.uy, 8, c.teamHex, 5, 0.8);
  embers(fx, now + 0.1, c.ox + c.ux * len * 0.5, c.oy + c.uy * len * 0.5, len * 0.4, 6, c.teamHex, 1.0, 0.2);
}

/** Every frame one of his Program shots is visible: the block itself, its light, and a gate left behind now and then. */
export function shotFlight(fx: FxKit, now: number, projId: number, _sx: number, _sy: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number, shed: boolean): void {
  const yaw = Math.atan2(ux, uy);
  fx.emit("hushSlabs", now, 0.09, x - ux * 0.55, h - 0.32, y - uy * 0.55, teamHex, HUSH_BONE, { sx0: 0.5, sy0: 0.64, sz0: 1.1, ry: yaw, p1: SLAB.monolith, p2: 1.3, p3: 1, tag: 5000 + projId });
  fx.lights.hold(now, 5000 + projId, x, h, y, HUSH_CANDLE, 2.4, 1.3, 0.09, 3);
  // Gates: the frame the block passed through stays standing for a moment. Debris is paced at 30 ms; a gate
  // is left at every third of those, about a pace apart at a shot's speed.
  if (shed && Math.floor(now / GATE_EVERY) !== Math.floor((now - 0.03) / GATE_EVERY)) {
    standing(fx, now, 0.36, x - ux * 0.5, h - 0.75, y - uy * 0.5, 0.9, 1.5, yaw, teamHex, 0.85, { p1: SLAB.frame, ex0: 0.08, p2: 0.95 });
  }
}
