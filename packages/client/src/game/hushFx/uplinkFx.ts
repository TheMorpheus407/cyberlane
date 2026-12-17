// HUSH's Uplink, his teleports and his re-entry, after his sponsor's pictogram: a candle flame in a box. While he
// channels, a box of candle light stands around him and grows with the channel, and the five lights over his head
// light one by one; at the end the box draws in to a line of light and he is gone. Where he arrives, the box
// stands first and the five lights are lit at once.
import type * as THREE from "three";
import type { BoneWorld } from "../heroFx/heroKit.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import type { ActiveUplinkChannel } from "../uplinkState.ts";
import { FLAME_COUNT, flameRow, litCount } from "./layout.ts";
import { HUSH_BONE, HUSH_CANDLE, PLATE, SLAB } from "./palette.ts";
import { candleLight, chips, dust, embers, flames, heldFlame, slab } from "./shapes.ts";

const BOX = 1.7;
const TAG = 3000;

/** The row of lights sits over his head, which is low while he keeps his vigil on one knee; without the socket, over a standing 2.3 m man. */
export function uplinkFocus(ch: ActiveUplinkChannel, boneWorld: BoneWorld, out: THREE.Vector3): void {
  if (boneWorld(ch.unitId, "socket_head_top", out)) out.set(ch.x, Math.max(1.5, out.y) + 0.45, ch.y);
  else out.set(ch.x, 2.62, ch.y);
}

/** Embers rise faster the further the channel is. */
export function uplinkMoteInterval(progress: number, anticipation: number): number {
  return 0.2 - 0.11 * progress - 0.05 * anticipation;
}

export function uplinkChannel(fx: FxKit, now: number, ch: ActiveUplinkChannel, focus: THREE.Vector3, mote: boolean): void {
  const tag = TAG + ch.unitId * 8;
  const team = ch.teamColor;
  // The box grows with the channel and draws in during the last moments.
  const side = BOX * (1 - 0.3 * ch.anticipation);
  const hgt = 1.2 + 2.1 * ch.progress + 0.6 * ch.anticipation;
  fx.emit("hushSlabs", now, 0.09, ch.x, 0.02, ch.y, team, HUSH_BONE, { sx0: side, sy0: hgt, sz0: side, p1: SLAB.light, p2: 0.85 + 0.5 * ch.progress + 0.5 * ch.anticipation, p3: 1, ex0: 0.6 + 0.8 * ch.progress, tag });
  fx.emit("hushSlabs", now, 0.09, ch.x, 0.02, ch.y, team, HUSH_BONE, { sx0: side, sy0: hgt, sz0: side, p1: SLAB.frame, p2: 0.9 + 0.4 * ch.anticipation, p3: 1, tag: tag + 1 });
  fx.emit("hushPlates", now, 0.09, ch.x, 0.088, ch.y, team, HUSH_BONE, { sx0: side + 0.9, sy0: 1, sz0: side + 0.9, p1: PLATE.stamp, p2: 0.9 + 0.5 * ch.progress, ex0: 0.3, tag: tag + 2 });

  const lit = litCount(ch.progress);
  const mid = (FLAME_COUNT - 1) / 2;
  for (let i = 0; i < FLAME_COUNT; i++) heldFlame(fx, now, tag + 3 + i, focus.x + (i - mid) * 0.32, focus.y, focus.z, 0.4 + 0.1 * ch.anticipation, i < lit, team, true);

  fx.lights.hold(now, tag, ch.x, 1.3, ch.y, HUSH_CANDLE, 3.0, 0.7 + 0.9 * ch.progress + 0.6 * ch.anticipation, 0.1, 3);
  if (mote) embers(fx, now, ch.x, ch.y, side * 0.45, 2, team, 1.1, 0.15);
}

/** He leaves: the box draws in to a line of light that goes up, and the five lights go out together. */
export function uplinkDepart(fx: FxKit, now: number, x: number, y: number, teamHex: number): void {
  slab(fx, now, 0.34, x, 0.02, y, BOX * 0.7, 3.9, BOX * 0.7, 0, teamHex, { sx1: 0.12, sz1: 0.12, sy1: 9, p1: SLAB.light, p2: 1.9, ex0: 1.6, easePower: 3.4 });
  slab(fx, now, 0.3, x, 0.02, y, BOX * 0.7, 3.9, BOX * 0.7, 0, teamHex, { sx1: 0.2, sz1: 0.2, sy1: 7, p1: SLAB.frame, ex3: 1, easePower: 3.4 });
  fx.emit("hushPlates", now, 1.1, x, 0.09, y, teamHex, HUSH_BONE, { sx0: BOX + 0.9, sy0: 1, sz0: BOX + 0.9, p1: PLATE.stamp, p2: 1.3, ex0: 0.3, ex3: 1 });
  flames(fx, now, flameRow(x, y, 1, 0, 0.32), teamHex, { height: 0.5, base: 2.9, life: 0.5, outFrom: 0.3, boxed: true, intensity: 1.5 });
  embers(fx, now + 0.1, x, y, 0.9, 12, teamHex, 1.5, 0.4);
  candleLight(fx, now, x, 1.6, y, 4.0, 2.4, 0.5, 0.012, 5);
}

/** He arrives (a teleport, or his re-entry on the base pad): the box stands, the lights are lit, the road is stamped. */
export function uplinkArrive(fx: FxKit, now: number, x: number, y: number, teamHex: number): void {
  slab(fx, now, 0.95, x, 0.02, y, 0.14, 8, 0.14, 0, teamHex, { sx1: BOX, sz1: BOX, sy1: 3.2, p1: SLAB.light, p2: 1.7, ex0: 1.5, easePower: 4 });
  slab(fx, now, 0.95, x, 0.02, y, 0.3, 6, 0.3, 0, teamHex, { sx1: BOX, sz1: BOX, sy1: 3.2, p1: SLAB.frame, ex3: 1, easePower: 4 });
  fx.emit("hushPlates", now, 1.2, x, 0.09, y, teamHex, HUSH_BONE, { sx0: BOX + 0.9, sy0: 1, sz0: BOX + 0.9, p1: PLATE.stamp, p2: 1.3, ex0: 0.3, ex3: 1 });
  flames(fx, now + 0.12, flameRow(x, y, 1, 0, 0.36), teamHex, { height: 0.5, base: 2.9, life: 1.5, lightOver: 0.25, lightOrder: "inOrder", outFrom: 0.8, boxed: true });
  dust(fx, now + 0.1, x, y, 1.3, 10);
  embers(fx, now + 0.15, x, y, 1.0, 8, teamHex, 1.3, 0.3);
  candleLight(fx, now, x, 1.6, y, 4.0, 2.2, 0.6, 0.02, 5);
}

/** The channel is broken: the box comes down in blocks and the lights that were lit go out. */
export function uplinkBreak(fx: FxKit, now: number, x: number, y: number, teamHex: number): void {
  slab(fx, now, 0.36, x, 0.02, y, BOX, 2.2, BOX, 0, teamHex, { p1: SLAB.frame, ex3: 0.6 });
  flames(fx, now, flameRow(x, y, 1, 0, 0.32), teamHex, { height: 0.4, base: 2.9, life: 0.4, lightOver: 0, outFrom: 0.05, boxed: true });
  chips(fx, now, x, 1.4, y, 0, 0, FLAME_COUNT * 2, teamHex, 3.2, 2);
  candleLight(fx, now, x, 1.3, y, 2.8, 1.0, 0.3, 0.012, 2);
}
