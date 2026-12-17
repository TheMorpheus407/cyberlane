// HALO's Uplink and teleports: he is called off stage. While he channels, a follow-spot holds him, a ring on the
// floor fills with the channel's progress and equaliser bars come alive around him one by one; in the last moment
// the spot narrows. Departure cuts the lights: the spot snaps to a line, the bars drop, and the barcode of his
// contract is read on the floor where he stood. Arrival is the lights coming back on.
import type * as THREE from "three";
import type { BoneWorld } from "../heroFx/heroKit.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import type { ActiveUplinkChannel } from "../uplinkState.ts";
import { barRing, barRow, glints, groundRings, HALO_COBALT, HALO_SILVER, spot } from "./draw.ts";
import { RING } from "./shaders.ts";
import { BARS } from "./stageShaders.ts";

const STAGE_RADIUS = 1.9;
const BREAK_RED = 0xff3b5c;
/** A channel is redrawn every frame; its parts expire this long after the last frame that drew them. */
const HOLD = 0.1;

/** Seconds between two rising glints for a channel at this progress and anticipation. */
export function uplinkMoteInterval(progress: number, anticipation: number): number {
  return anticipation > 0 ? 0.03 : progress < 0.5 ? 0.11 : 0.06;
}

/** Share of the bar ring that is live at a channel's progress: the bars lead the ring a little and end full. */
export function liveBars(progress: number): number {
  return Math.min(1, Math.max(0, progress) * 1.08 + 0.04);
}

/** One frame of a running channel. */
export function uplinkChannel(kit: FxKit, now: number, ch: ActiveUplinkChannel, boneWorld: BoneWorld, mote: boolean, scratch: THREE.Vector3): void {
  const p = ch.progress;
  const ant = ch.anticipation;
  const tag = ch.unitId;
  spot(kit, now, HOLD, ch.x, ch.y, 1.25 - 0.55 * ant, 6.5, ch.teamColor, { held: true, hdr: 0.85 + 0.35 * p + 0.6 * ant, shafts: 1.2, tag: 4000 + tag });
  groundRings(kit, now, HOLD, ch.x, ch.y, STAGE_RADIUS, ch.teamColor, { mode: RING.progress, span: p, weight: 1 + ant, hdr: 1.05 + 0.4 * ant, tag: 4100 + tag });
  barRing(kit, now, HOLD, ch.x, ch.y, STAGE_RADIUS * 0.84, 0.9 + 0.5 * ant, ch.teamColor, { mode: BARS.level, level: liveBars(p), hdr: 1.0 + 0.3 * ant, tag: 4200 + tag });
  kit.lights.hold(now, 4000 + tag, ch.x, 1.5, ch.y, HALO_COBALT, 2.6, 0.9 + 0.5 * p + 0.6 * ant, 0.09, 4);
  if (!mote) return;
  // Glints leave the mic head while he speaks into it; without the bone they rise from the floor ring.
  const a = Math.random() * Math.PI * 2;
  const fromMic = boneWorld(ch.unitId, "socket_hand_r", scratch);
  kit.sparks.emit(
    now,
    SparkKind.Diamond,
    fromMic ? scratch.x : ch.x + Math.sin(a) * STAGE_RADIUS * 0.8,
    fromMic ? scratch.y + 0.1 : 0.2,
    fromMic ? scratch.z : ch.y + Math.cos(a) * STAGE_RADIUS * 0.8,
    Math.sin(a) * 0.5,
    1.6 + Math.random() * 1.4 + ant * 2,
    Math.cos(a) * 0.5,
    Math.random() < 0.5 ? HALO_SILVER : ch.teamColor,
    0.07,
    0.7,
    1.7,
    { gravity: -0.4, drag: 0.6 },
  );
}

/** He leaves: the lights are cut. */
export function uplinkDepart(kit: FxKit, now: number, x: number, y: number, teamHex: number): void {
  spot(kit, now, 0.3, x, y, 0.7, 9, teamHex, { radiusEnd: 0.05, hdr: 2.0, shafts: 0 });
  groundRings(kit, now, 0.5, x, y, STAGE_RADIUS * 1.5, teamHex, { count: 3, from: 0.5, gapAt: 2.4, hdr: 1.2 });
  barRing(kit, now, 0.5, x, y, STAGE_RADIUS * 0.84, 1.4, teamHex, { mode: BARS.flatline, hdr: 1.1 });
  kit.emit("halo:code", now + 0.1, 1.0, x - 1.0, 0.07, y + 0.5, teamHex, HALO_COBALT, { sx0: 0.5, sy0: 1, sz0: 2.0, ry: Math.PI / 2, p2: 1.0 });
  kit.sparks.starFlare(now, x, 1.3, y, HALO_SILVER, 1.5, 0.12, 2.5);
  glints(kit, now, x, 1.2, y, teamHex, 16, 7, { x: 0, y: 1, z: 0, coneSpread: 0.9 });
  kit.lights.burst(now, x, 1.4, y, HALO_COBALT, 3.0, 2.2, 0.3, 0.01, 4);
}

/** He arrives (also on the base pad after a death): the spot slams on and opens, the bars answer once. */
export function uplinkArrive(kit: FxKit, now: number, x: number, y: number, teamHex: number): void {
  spot(kit, now, 0.7, x, y, 0.2, 7, teamHex, { radiusEnd: 1.3, hdr: 1.5, shafts: 1.4 });
  groundRings(kit, now, 0.55, x, y, STAGE_RADIUS, teamHex, { count: 3, from: 0.2, gapAt: 0.7, pool: 0.8, hdr: 1.2 });
  barRing(kit, now + 0.05, 0.75, x, y, STAGE_RADIUS * 0.84, 1.3, teamHex, { mode: BARS.beat, hdr: 1.1 });
  kit.sparks.starFlare(now + 0.05, x, 1.3, y, HALO_SILVER, 1.4, 0.14, 2.5);
  glints(kit, now, x, 0.3, y, teamHex, 14, 6, { x: 0, y: 1, z: 0, coneSpread: 1.2 });
  kit.sparks.embers(now, x, y, STAGE_RADIUS * 0.8, teamHex, HALO_SILVER, kit.scaledCount(8), 1.1, 0.2);
  kit.lights.burst(now, x, 1.4, y, HALO_COBALT, 2.8, 2.0, 0.6, 0.02, 4);
}

/** The channel was cut: the waveform goes flat in the break colour. */
export function uplinkBreak(kit: FxKit, now: number, x: number, y: number, teamHex: number): void {
  barRing(kit, now, 0.5, x, y, STAGE_RADIUS * 0.84, 1.1, BREAK_RED, { mode: BARS.flatline, hdr: 1.0 });
  barRow(kit, now, 0.55, x, y + 0.9, 1.3, 0.8, BREAK_RED, { mode: BARS.flatline, hdr: 1.0 });
  kit.sparks.burst(now, x, 1.1, y, BREAK_RED, teamHex, kit.scaledCount(10), 7, undefined, 1.0, 1.6);
  kit.lights.burst(now, x, 1.0, y, BREAK_RED, 2.4, 1.2, 0.34, 0.015, 2);
}
