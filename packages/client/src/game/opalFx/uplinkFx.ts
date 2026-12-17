// OPAL's Uplink, its teleports and her re-entry: she is put on display. A case of pearl light stands round her
// and one upright oval turns slowly inside it, like a product on a turntable. Four states a still can tell apart:
//   ramp-up   the rim on the road fills, the case's seams climb, the oval turns slowly;
//   peak      the oval narrows toward a line and brightens, the seams reach the top;
//   warp      the oval closes to a hairline, a lance of light leaves upward, she is gone;
//   aftermath the rim fades on the road and mist hangs.
import type { ActiveUplinkChannel } from "../uplinkState.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { CAMERA_LEAN, GROUND, ICE, LILAC, LINE, mist, ovalFrame, PEARL, POOL } from "./pools.ts";

const CASE_RADIUS = 1.05;
const RIM_RADIUS = 1.7;
const BREAK_RED = 0xff3b5c;
/** A channel is redrawn every frame; its parts expire this long after the last frame that drew them. */
const HOLD = 0.1;

/** Seconds between two rising mist dots for a channel at this progress and anticipation. */
export function uplinkMoteInterval(progress: number, anticipation: number): number {
  return anticipation > 0 ? 0.03 : progress < 0.5 ? 0.12 : 0.07;
}

/** One frame of a running channel. */
export function uplinkChannel(fx: FxKit, now: number, ch: ActiveUplinkChannel, mote: boolean): void {
  const p = ch.progress;
  const ant = ch.anticipation;
  const tag = ch.unitId;

  fx.emit(POOL.ground, now, HOLD, ch.x, 0.092, ch.y, ch.teamColor, LILAC, {
    sx0: RIM_RADIUS,
    sy0: 1,
    sz0: RIM_RADIUS,
    p1: GROUND.uplink,
    p2: 0.95 + 0.3 * ant,
    ex0: p,
    ex1: 0.25 + 0.4 * p,
    ex2: ch.enemy ? 1 : 0,
    tag: 4000 + tag,
  });
  fx.emit(POOL.case, now, HOLD, ch.x, 0.05, ch.y, ch.teamColor, LILAC, {
    sx0: CASE_RADIUS - 0.2 * ant,
    sy0: 2.2,
    sz0: CASE_RADIUS - 0.2 * ant,
    p2: 0.7 + 0.4 * p + 0.5 * ant,
    ex0: Math.max(p, ant),
    ex1: ch.enemy ? 1 : 0,
    tag: 4100 + tag,
  });
  // The oval on its turntable: slow and even, never faster than a display would turn, until the last moments.
  const turn = ch.startedAt + (now - ch.startedAt) * 0.9 + ant * ant * 5;
  fx.emit(POOL.frame, now, HOLD, ch.x, 1.32, ch.y, ch.teamColor, LILAC, {
    sx0: 1.5 * (1 - 0.35 * ant),
    sy0: 1.5,
    sz0: 1.5,
    ry: turn,
    p1: 0.15 + p,
    p2: 0.9 + 0.3 * p + 0.5 * ant,
    p3: LINE.whole,
    ex0: 0.3,
    ex2: 0.5 + 0.5 * ant,
    tag: 4200 + tag,
  });
  fx.lights.hold(now, 4000 + tag, ch.x, 1.3, ch.y, PEARL, 2.6, 0.5 + 0.6 * p + 0.8 * ant, HOLD, 2);
  if (!mote) return;
  const a = Math.random() * Math.PI * 2;
  fx.sparks.emit(now, SparkKind.Ember, ch.x + Math.cos(a) * CASE_RADIUS * 0.9, 0.15, ch.y + Math.sin(a) * CASE_RADIUS * 0.9, 0, 1.1 + 1.4 * ant, 0, Math.random() < 0.5 ? PEARL : ICE, 0.06, 1.1, 1.5, { gravity: -0.5, drag: 0.6 });
}

/** A lance of light along the vertical through `x`/`y`: upward for a departure, downward for an arrival. */
function verticalLance(fx: FxKit, now: number, x: number, y: number, up: boolean, teamHex: number): void {
  fx.emit(POOL.spear, now, 0.34, x, up ? 0.6 : 7, y, teamHex, LILAC, {
    sx0: 0.5,
    sy0: 0.5,
    sz0: 2.2,
    sx1: 0.2,
    sy1: 0.2,
    sz1: 6.4,
    vy: up ? 9 : -4,
    rx: up ? -Math.PI / 2 : Math.PI / 2,
    p1: 0.1,
    p2: 1.4,
    ex0: 0.3,
    easePower: 3,
  });
}

export function uplinkDepart(fx: FxKit, now: number, x: number, y: number, teamHex: number): void {
  // The oval shuts to a hairline, then the light leaves.
  ovalFrame(fx, now, 0.26, x, 1.32, y, 0, 1.5, 1.5, teamHex, { sx0: 1.0, sy0: 1.5, sz0: 1.5, sx1: 0.03, sy1: 1.9, sz1: 1.5, rx: CAMERA_LEAN, p2: 1.8, easePower: 2 });
  verticalLance(fx, now + 0.05, x, y, true, teamHex);
  fx.sparks.starFlare(now, x, 1.3, y, 0xffffff, 1.3, 0.14, 2.2);
  fx.emit(POOL.ground, now, 1.1, x, 0.092, y, teamHex, LILAC, { sx0: RIM_RADIUS, sy0: 1, sz0: RIM_RADIUS, p1: GROUND.seal, p2: 1.0, ex1: 0.5 });
  mist(fx, now, x, 1.0, y, 0, 0, 10, 1.4, 1.2);
  fx.lights.burst(now, x, 1.4, y, PEARL, 3.4, 2.2, 0.4, 0.015, 4);
}

export function uplinkArrive(fx: FxKit, now: number, x: number, y: number, teamHex: number): void {
  verticalLance(fx, now, x, y, false, teamHex);
  // The oval opens out of the hairline the lance left.
  ovalFrame(fx, now + 0.1, 0.5, x, 1.32, y, 0, 1.5, 1.5, teamHex, { sx0: 0.03, sy0: 1.9, sz0: 1.5, sx1: 1.5, sy1: 1.5, sz1: 1.5, rx: CAMERA_LEAN, p2: 1.8, easePower: 3 });
  fx.emit(POOL.mirror, now + 0.1, 0.5, x, 1.32, y - 0.02, teamHex, LILAC, { sx0: 0.2, sy0: 1.4, sz0: 1, sx1: 1.4, sy1: 1.4, rx: CAMERA_LEAN, p2: 1.3, ex0: 0.3, easePower: 3 });
  fx.emit(POOL.ground, now + 0.1, 1.0, x, 0.092, y, teamHex, LILAC, { sx0: 0.6, sy0: 1, sz0: 0.6, sx1: RIM_RADIUS, sz1: RIM_RADIUS, p1: GROUND.seal, p2: 1.2, ex1: 0.6, easePower: 3 });
  fx.sparks.starFlare(now + 0.1, x, 1.3, y, 0xffffff, 1.1, 0.14, 2.2);
  mist(fx, now + 0.1, x, 0.8, y, 0, 0, 10, 1.6, 1.1);
  fx.lights.burst(now + 0.08, x, 1.2, y, PEARL, 3.4, 2.0, 0.5, 0.02, 4);
}

/** The channel was broken: the oval cracks. */
export function uplinkBreak(fx: FxKit, now: number, x: number, y: number, teamHex: number): void {
  ovalFrame(fx, now, 0.4, x, 1.32, y, 0, 1.5, 1.7, BREAK_RED, { p1: -1, p2: 1.1, ex0: 0.8 });
  for (let i = 0; i < 3; i++) {
    fx.emit(POOL.seam, now + i * 0.03, 0.4, x + (i - 1) * 0.5, 0.5 + i * 0.25, y, teamHex, LILAC, { sx0: 0.045, sy0: 1.3, sz0: 1, rz: (i - 1) * 0.5, p1: -1, p2: 1.3, p3: LINE.closing, ex1: 1 });
  }
  fx.sparks.burst(now, x, 1.3, y, PEARL, BREAK_RED, fx.scaledCount(10), 6, undefined, 0.9, 1.6);
  fx.lights.burst(now, x, 1.2, y, BREAK_RED, 2.6, 1.3, 0.3, 0.015, 3);
}
