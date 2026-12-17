// HUSH's dash: an upright shoulder-barge. A gate stands where he sets off, a wall of slabs stands up in his wake
// (tall where he broke through, stepping down behind him), and the road is stamped where he arrives. No speed
// lines: nothing about him is quick or sharp, he simply goes through.
import type { HeroCast } from "../heroFx/heroKit.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { wakeSlabHeight } from "./layout.ts";
import { HUSH_BONE, HUSH_CANDLE, PLATE, SLAB } from "./palette.ts";
import { candleLight, chips, dust, embers, slab, standing } from "./shapes.ts";

/** Slabs dropped so far in each unit's running dash, and when the last one was dropped. */
const wake = new Map<number, { count: number; at: number }>();

/** Key press: the path on the road at its length, the gate he will go through, his shoulder set forward. */
export function dashLaunch(fx: FxKit, now: number, cast: HeroCast): void {
  const c = cast.shape;
  const len = cast.dashLength;
  fx.emit("hushPlates", now, c.windup + 0.45, c.ox + c.ux * len * 0.5, 0.088, c.oy + c.uy * len * 0.5, c.teamHex, HUSH_BONE, { sx0: 1.3, sy0: 1, sz0: len, ry: c.yaw, p1: PLATE.lane, p2: 1.05, ex0: 7 });
  standing(fx, now, c.windup + 0.4, c.ox + c.ux * 0.7, 0.02, c.oy + c.uy * 0.7, 1.5, 2.4, c.yaw, c.teamHex, 1.06, { p1: SLAB.frame, ex0: 0.12, ex3: 1 });
  fx.motion.push(c.unitId, now + c.windup, { dirX: c.ux, dirZ: c.uy, tilt: 0.1, life: 0.42, attack: 0.25 });
  fx.kick(c.unitId, c.ux, c.uy, 3.2, 110);
  candleLight(fx, now, c.ox, 1.1, c.oy, 2.6, 1.4, c.windup + 0.3, 0.02, 3);
}

/** The release: he is through the gate; chips and dust where he stood, the stamp where he will stand. */
export function dashRelease(fx: FxKit, now: number, cast: HeroCast): void {
  const c = cast.shape;
  const ex = c.ox + c.ux * cast.dashLength;
  const ez = c.oy + c.uy * cast.dashLength;
  chips(fx, now, c.ox + c.ux * 0.7, 1.1, c.oy + c.uy * 0.7, c.ux, c.uy, 10, c.teamHex, 5.5, 1.2);
  dust(fx, now, c.ox, c.oy, 1.2, 8);
  fx.schedule(now + 0.1, (at) => {
    fx.emit("hushPlates", at, 0.9, ex, 0.09, ez, c.teamHex, HUSH_BONE, { sx0: 2.0, sy0: 1, sz0: 2.0, ry: c.yaw, p1: PLATE.crack, p2: 1.2, ex0: 0.3, ex1: 0.6 });
    dust(fx, at, ex, ez, 1.3, 10);
    embers(fx, at, ex, ez, 1.0, 5, c.teamHex, 1.0, 0.3);
    candleLight(fx, at, ex, 0.9, ez, 2.8, 1.5, 0.4, 0.015, 3);
  });
}

/** Every frame he moves at dash speed: every 30 ms a slab stands up across his path where he just was. */
export function dashFrame(fx: FxKit, now: number, unitId: number, x: number, y: number, ux: number, uy: number, teamHex: number, emit: boolean): void {
  fx.lights.hold(now, 2000 + unitId, x, 1.1, y, HUSH_CANDLE, 2.6, 1.2, 0.1, 3);
  if (!emit) return;
  let run = wake.get(unitId);
  if (!run || now - run.at > 0.25) {
    run = { count: 0, at: now };
    wake.set(unitId, run);
  }
  const hgt = wakeSlabHeight(run.count);
  slab(fx, now, 0.62, x - ux * 0.9, 0.02, y - uy * 0.9, 1.5, hgt, 0.5, Math.atan2(ux, uy), teamHex, { sy0: hgt * 0.5, sy1: hgt, easePower: 4, ex3: 1, p2: 1.2 });
  run.count++;
  run.at = now;
}
