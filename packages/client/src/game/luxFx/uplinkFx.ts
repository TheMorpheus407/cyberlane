// LUX's Uplink, its two teleports and her re-entry. Her uplink implant is a broadcast antenna, so the channel is
// a broadcast going live, told in states a viewer can tell apart in a still:
//   ramp-up   a ring on the road fills clockwise with the channel, her crown is lit, PIP's record dot blinks,
//             a lamp's haze comes up on her;
//   peak      (the last moments) an iris draws shut over the ring and the haze narrows;
//   cut       a flash, one line up, she is gone; the closed iris fades on the road;
//   arrival   a line down, the iris opens, the ring draws tight around her.
// She stays visible throughout: the haze covers almost nothing and every mark on the road stands back inside
// her team ring.
import type { ActiveUplinkChannel } from "../uplinkState.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { GLYPH, SHUTTER_OPENS } from "./glyphShader.ts";
import { BEAM, LIGHT } from "./lightShader.ts";
import type { LuxKit } from "./draw.ts";
import { onSocket } from "./draw.ts";
import { glitter, sparkle } from "./marks.ts";
import { LUX_CHAMPAGNE, LUX_CUT_RED, LUX_PEARL } from "./palette.ts";
import { LUX_SOCKET_HEIGHT } from "./sockets.ts";

/** Radius of the ring on the road, metres (the quad is a little larger than the circle drawn on it). */
const RING = 1.9;
const RING_QUAD = RING / 0.9;
/** A channel is redrawn every frame; its parts expire this long after the last frame that drew them. */
const HOLD = 0.1;

/** Seconds between two rising motes for a channel at this progress and anticipation. */
export function uplinkMoteInterval(progress: number, anticipation: number): number {
  return anticipation > 0 ? 0.03 : progress < 0.5 ? 0.11 : 0.07;
}

/** One frame of a running channel; `mote` says whether a mote is due. */
export function uplinkChannel(kit: LuxKit, now: number, ch: ActiveUplinkChannel, mote: boolean): void {
  const p = ch.progress;
  const ant = ch.anticipation;
  const id = ch.unitId;
  const led = ch.enemy ? LUX_CUT_RED : ch.teamColor;

  kit.emit("flatGlyphs", now, HOLD, ch.x, 0.095, ch.y, led, LUX_CHAMPAGNE, {
    sx0: RING_QUAD,
    sy0: 1,
    sz0: RING_QUAD,
    ry: Math.PI,
    p1: GLYPH.ring,
    p2: 1.4 + 0.3 * ant,
    p3: 1,
    ex0: Math.max(0.002, p),
    ex1: 0.9,
    ex2: 1,
    ex3: 1,
    tag: 4000 + id,
  });
  if (ant > 0) {
    kit.emit("flatGlyphs", now, HOLD, ch.x, 0.1, ch.y, led, LUX_CHAMPAGNE, {
      sx0: RING_QUAD,
      sy0: 1,
      sz0: RING_QUAD,
      p1: GLYPH.shutter,
      p2: 1.2,
      p3: 1,
      ex0: 1 - ant,
      ex1: 0.7,
      ex2: 1,
      ex3: 0.25 * ant,
      tag: 4100 + id,
    });
  }
  const crown = 0.3 + 0.12 * p + 0.08 * ant;
  kit.emit("flatGlyphs", now, HOLD, 0, 0.3, 0, led, LUX_CHAMPAGNE, {
    ...onSocket(id, "headTop", ch.x, LUX_SOCKET_HEIGHT.headTop, ch.y),
    sx0: crown,
    sy0: 1,
    sz0: crown,
    p1: GLYPH.ring,
    p2: 1.5 + 0.4 * p,
    p3: 1,
    ex1: 2.2,
    ex3: 1,
    tag: 4200 + id,
  });
  const haze = 1.3 - 0.5 * ant;
  kit.emit("cones", now, HOLD, ch.x, 0.02, ch.y, led, LUX_CHAMPAGNE, {
    sx0: haze,
    sy0: 7 + 2 * p,
    sz0: haze,
    p1: LIGHT.cone,
    p2: 1.4,
    p3: 1,
    ex0: 0.3 + 0.4 * p + 0.5 * ant,
    tag: 4300 + id,
  });
  // "We're live": the record dot beside PIP.
  kit.emit("glyphs", now, HOLD, 0, 0.17, 0, led, LUX_CHAMPAGNE, {
    ...onSocket(id, "pip", ch.x, LUX_SOCKET_HEIGHT.pip, ch.y),
    billboard: true,
    sx0: 0.07,
    p1: GLYPH.recDot,
    p2: 1.6,
    p3: 1,
    tag: 4400 + id,
  });

  if (mote) {
    const a = Math.random() * Math.PI * 2;
    const rr = 0.7 + Math.random() * 0.9;
    kit.sparks.emit(now, ant > 0 ? SparkKind.Streak : SparkKind.Ember, ch.x + Math.cos(a) * rr, 0.3 + Math.random() * 1.4, ch.y + Math.sin(a) * rr, 0, 1.6 + 2 * p + 5 * ant, 0, Math.random() < 0.5 ? LUX_PEARL : led, 0.08 + Math.random() * 0.06, 1.0 + Math.random() * 0.4, 1.6, {
      gravity: -0.8,
      drag: 0.5,
    });
  }
  kit.lights.hold(now, 4000 + id, ch.x, 1.6, ch.y, LUX_PEARL, 2.6, 0.48 + 0.3 * p + 0.36 * ant, 0.09, 4);
}

/** A vertical line of light between the road and far above it; `down` runs it from above. */
function line(kit: LuxKit, now: number, x: number, y: number, teamHex: number, down: boolean): void {
  kit.emit("beams", now, 0.3, x, down ? 15 : 0.2, y, teamHex, LUX_CHAMPAGNE, {
    aimX: x,
    aimY: down ? 0.2 : 15,
    aimZ: y + 0.001,
    sx0: 0.28,
    sy0: 0.28,
    sz0: 1,
    p1: BEAM.shot,
    p2: 1.4,
    ex0: 15,
  });
}

/** What stays on the road for a second: the ring, and motes rising from it. */
function aftermath(kit: LuxKit, now: number, x: number, y: number, teamHex: number, from: number, to: number): void {
  kit.emit("flatGlyphs", now, 0.9, x, 0.095, y, teamHex, LUX_CHAMPAGNE, {
    sx0: RING_QUAD * from,
    sy0: 1,
    sz0: RING_QUAD * from,
    sx1: RING_QUAD * to,
    sz1: RING_QUAD * to,
    p1: GLYPH.ring,
    p2: 1.5,
    ex1: 0.8,
    ex2: 1,
    easePower: 4,
  });
  kit.sparks.embers(now, x, y, RING * 0.9, LUX_PEARL, teamHex, kit.scaledCount(10), 1.2, 0.2);
}

/** The cut: she leaves. A flash at her chest, a line up, the closed iris fading where she stood. */
export function uplinkDepart(kit: LuxKit, now: number, x: number, y: number, teamHex: number): void {
  line(kit, now, x, y, teamHex, false);
  kit.emit("flatGlyphs", now, 0.5, x, 0.1, y, teamHex, LUX_CHAMPAGNE, { sx0: RING_QUAD, sy0: 1, sz0: RING_QUAD, p1: GLYPH.shutter, p2: 1.2, ex0: 0, ex1: 0.7, ex2: 1, ex3: 0.3 });
  sparkle(kit, now, x, 1.3, y, 1.9, 0.16);
  aftermath(kit, now, x, y, teamHex, 1, 1.5);
  glitter(kit, now, x, 1.2, y, 0, 1, 0, 14, 7, 0.5);
  kit.lights.burst(now, x, 1.6, y, LUX_PEARL, 3.0, 1.32, 0.4, 0.015, 4);
}

/** She arrives (base pad after an Uplink, or re-entry): a line down, the iris opens, the ring draws tight. */
export function uplinkArrive(kit: LuxKit, now: number, x: number, y: number, teamHex: number): void {
  line(kit, now, x, y, teamHex, true);
  kit.emit("flatGlyphs", now, 0.5, x, 0.1, y, teamHex, LUX_CHAMPAGNE, { sx0: RING_QUAD, sy0: 1, sz0: RING_QUAD, p1: GLYPH.shutter, p2: 1.2, ex0: SHUTTER_OPENS, ex1: 0.7, ex2: 1, ex3: 0.3 });
  kit.emit("cones", now, 0.6, x, 0.02, y, teamHex, LUX_CHAMPAGNE, { sx0: 1.2, sy0: 8, sz0: 1.2, p1: LIGHT.cone, p2: 1.5 });
  kit.schedule(now + 0.05, (at) => sparkle(kit, at, x, 1.3, y, 1.7, 0.16));
  aftermath(kit, now + 0.05, x, y, teamHex, 1.7, 1);
  kit.lights.burst(now, x, 1.4, y, LUX_PEARL, 3.0, 1.32, 0.6, 0.02, 4);
}

/** The channel was cut: the ring breaks in the cut colour and the feed's glitter falls. */
export function uplinkBreak(kit: LuxKit, now: number, x: number, y: number): void {
  kit.emit("flatGlyphs", now, 0.5, x, 0.095, y, LUX_CUT_RED, LUX_CUT_RED, { sx0: RING_QUAD, sy0: 1, sz0: RING_QUAD, sx1: RING_QUAD * 1.15, sz1: RING_QUAD * 1.15, p1: GLYPH.ring, p2: 1.5, ex0: 0.62, ex1: 1.0, ex2: 1, ex3: 1 });
  kit.emit("flatGlyphs", now, 0.4, x, 0.1, y, LUX_CUT_RED, LUX_CUT_RED, { sx0: RING_QUAD, sy0: 1, sz0: RING_QUAD, p1: GLYPH.shutter, p2: 1.2, ex0: 0.12, ex1: 0.7, ex2: 1, ex3: 0.3 });
  glitter(kit, now, x, 1.2, y, 0, 0.6, 0, 10, 5, 1.0);
  kit.lights.burst(now, x, 1.0, y, LUX_CUT_RED, 2.4, 0.72, 0.34, 0.015, 2);
}
