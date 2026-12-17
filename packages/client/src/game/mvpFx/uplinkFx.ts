// MVP's Uplink, its teleports and her re-entry: she is the dancer on a music box.
//   channel  a pinned disc turns under her, the key over her head winds click by click, a note rises now and then;
//   peak     (the last moments) the mainspring under the disc winds tight and the key races;
//   depart   the spring lets go: rims shoot upward, she is gone;
//   arrive   the rims come down, the spring unwinds across the pad, the key gives one last turn;
//   break    the winding fails: cracks mended with gold run across the disc, cogs fall.
// She stays visible throughout: everything lies on the road or above her head, nothing wraps her body.
import type { ActiveUplinkChannel } from "../uplinkState.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { cogChips, MVP_TAG } from "./basicAttackFx.ts";
import { FACE_CAMERA, gear, ring, seal } from "./draw.ts";
import { MVP_BRASS, MVP_IVORY, MVP_KINTSUGI } from "./palette.ts";
import { GEAR, RING, SEAL } from "./shaders.ts";

const DISC_RADIUS = 1.9;
/** The key stands beside her at shoulder height, clear of her bar. */
const KEY_HEIGHT = 1.7;
const KEY_SIDE = -1.05;
/** A channel is redrawn every frame; its parts expire this long after the last frame that drew them. */
const HOLD = 0.1;
const TAU = Math.PI * 2;

export function uplinkMoteInterval(progress: number, anticipation: number): number {
  return anticipation > 0 ? 0.05 : progress < 0.5 ? 0.22 : 0.13;
}

export function uplinkChannel(fx: FxKit, now: number, ch: ActiveUplinkChannel, mote: boolean): void {
  const p = ch.progress;
  const ant = ch.anticipation;
  const tag = MVP_TAG + 12000 + ch.unitId * 4;
  const elapsed = ch.totalSeconds - ch.remainingSeconds;

  seal(fx, now, HOLD, ch.x, 0.09, ch.y, ch.teamColor, { style: SEAL.disc, size: DISC_RADIUS, phase: elapsed * (0.9 + 0.8 * p) + ant * ant * 2.5, ground: true, hdr: 0.8 + 0.25 * p + 0.25 * ant, tag });
  if (ant > 0) {
    seal(fx, now, HOLD, ch.x, 0.1, ch.y, ch.teamColor, { style: SEAL.spring, size: DISC_RADIUS * (0.95 - 0.4 * ant), count: 5, speed: -16, ground: true, hdr: 1.0 + 0.5 * ant, tag: tag + 1 });
  }
  // The key winds an eighth of a turn per click; the clicks come faster as the channel fills.
  const clicks = elapsed * 2.5 + p * p * elapsed * 3.5;
  const stepped = Math.floor(clicks) + Math.min(1, (clicks % 1) / 0.3);
  seal(fx, now, HOLD, ch.x + KEY_SIDE, KEY_HEIGHT, ch.y, ch.teamColor, { style: SEAL.key, size: 0.42 + 0.12 * p, phase: (stepped * TAU) / 8, tilt: FACE_CAMERA + 0.9, hdr: 1.2 + 0.4 * ant, tag: tag + 2 });
  gear(fx, now, HOLD, ch.x + KEY_SIDE, KEY_HEIGHT - 0.02, ch.y, ch.teamColor, { style: GEAR.pins, size: 0.66 + 0.1 * p, teeth: 12, phase: (TAU * p * 11) / 12, tilt: FACE_CAMERA, hdr: 0.9 + 0.4 * p, tag: tag + 3 });
  fx.lights.hold(now, tag, ch.x, 1.3, ch.y, MVP_BRASS, 2.6, 0.5 + 0.7 * p + 0.6 * ant, HOLD, 2);

  if (mote) {
    // A note of the music box: one pin leaves the disc and rises past her.
    const a = Math.random() * TAU;
    const r = DISC_RADIUS * (0.45 + Math.random() * 0.5);
    fx.sparks.emit(now, SparkKind.Ember, ch.x + Math.sin(a) * r, 0.15, ch.y + Math.cos(a) * r, 0, 1.6 + Math.random() * 1.2, 0, Math.random() < 0.3 ? ch.teamColor : MVP_IVORY, 0.1, 0.9, 1.7, { gravity: -0.4, drag: 0.6 });
  }
}

/** Three rims on the vertical through a point, travelling at `speed` (up when positive). */
function rimColumn(fx: FxKit, now: number, x: number, y: number, fromHeight: number, speed: number, teamHex: number): void {
  for (let i = 0; i < 3; i++) {
    fx.schedule(now + i * 0.05, (t) => ring(fx, t, 0.42, x, fromHeight, y, teamHex, { style: RING.rim, radius: 1.05 - i * 0.22, radius1: 0.55 - i * 0.1, count: 16, vy: speed * (1 + i * 0.3), spin: 5, hdr: 1.3, ease: 2.0 }));
  }
}

export function uplinkDepart(fx: FxKit, now: number, x: number, y: number, teamHex: number): void {
  rimColumn(fx, now, x, y, 0.3, 9, teamHex);
  seal(fx, now, 0.5, x, 0.09, y, teamHex, { style: SEAL.spring, size: 0.9, size1: DISC_RADIUS * 1.15, count: 4, speed: 12, ground: true, hdr: 1.3, ease: 3.4 });
  fx.sparks.starFlare(now, x, 1.25, y, MVP_IVORY, 1.5, 0.14, 2.4);
  cogChips(fx, now, x, 1.0, y, 0, 1, 10, 4, teamHex);
  fx.sparks.embers(now, x, y, DISC_RADIUS * 0.7, MVP_BRASS, teamHex, fx.scaledCount(8), 1.0, 0.2);
  fx.lights.burst(now, x, 1.4, y, MVP_BRASS, 3.6, 2.2, 0.4, 0.015, 4);
}

export function uplinkArrive(fx: FxKit, now: number, x: number, y: number, teamHex: number): void {
  rimColumn(fx, now, x, y, 4.2, -8.5, teamHex);
  fx.schedule(now + 0.16, (t) => {
    seal(fx, t, 0.7, x, 0.09, y, teamHex, { style: SEAL.spring, size: 0.7, size1: DISC_RADIUS, count: 4, speed: 8, ground: true, hdr: 1.25, ease: 3.2 });
    seal(fx, t, 0.6, x + KEY_SIDE, KEY_HEIGHT, y, teamHex, { style: SEAL.key, size: 0.6, size1: 0.48, speed: 10, tilt: FACE_CAMERA + 0.9, hdr: 1.3 });
    ring(fx, t, 0.5, x, 0.11, y, teamHex, { style: RING.chime, radius: 0.8, radius1: DISC_RADIUS * 1.1, count: 12, hdr: 1.15, ease: 3.0 });
    fx.sparks.starFlare(t, x, 1.2, y, MVP_IVORY, 1.2, 0.13, 2.2);
    fx.sparks.embers(t, x, y, DISC_RADIUS * 0.8, MVP_BRASS, teamHex, fx.scaledCount(8), 1.0, 0.2);
    fx.lights.burst(t, x, 1.2, y, MVP_BRASS, 3.4, 2.0, 0.45, 0.015, 4);
  });
}

export function uplinkBreak(fx: FxKit, now: number, x: number, y: number, teamHex: number): void {
  seal(fx, now, 0.6, x, 0.095, y, teamHex, { style: SEAL.cracks, size: DISC_RADIUS, phase: (now * 7) % 5, ground: true, hdr: 1.4 });
  cogChips(fx, now, x, 1.6, y, 0, 1, 12, 3.5, MVP_KINTSUGI);
  fx.lights.burst(now, x, 1.0, y, MVP_KINTSUGI, 2.4, 1.2, 0.34, 0.015, 2);
}
