// SUDO's Uplink, its two teleports and her re-entry.
// The channel is told in four states a viewer can tell apart in a still:
//   ramp-up   the seal's arc fills and one ribbon climbs around her, from her feet to above her head;
//   peak      (the last moments) the column narrows and brightens, the ribbon tightens and spins up;
//   warp      a line shoots up out of the column, a flash at her chest, she is gone;
//   aftermath the seal fades on the road and embers rise.
// She stays visible throughout: one ribbon, no stacked rings, and the seal stands back inside her team ring.
import type { ActiveUplinkChannel } from "../uplinkState.ts";
import type { FxKit } from "./fxKit.ts";
import { CORE_WHITE, SUDO_APRICOT } from "./fxKit.ts";
import { SparkKind } from "./sparks.ts";
import { STROKE } from "./strokeShader.ts";

const SEAL_RADIUS = 2.0;
const BREAK_RED = 0xff3b5c;
/** A channel is redrawn every frame; its parts expire this long after the last frame that drew them. */
const HOLD = 0.1;

/** Seconds between two rising motes for a channel at this progress and anticipation. */
export function uplinkMoteInterval(progress: number, anticipation: number): number {
  return anticipation > 0 ? 0.022 : progress < 0.5 ? 0.075 : 0.045;
}

/** One frame of a running channel. `crown` is where her tail tip is; `mote` says whether a mote is due. */
export function uplinkChannel(kit: FxKit, now: number, ch: ActiveUplinkChannel, crown: { x: number; y: number; z: number }, mote: boolean): void {
  const p = ch.progress;
  const ant = ch.anticipation;
  const tag = ch.unitId;

  kit.emit("seals", now, HOLD, ch.x, 0.092, ch.y, ch.teamColor, SUDO_APRICOT, {
    sx0: SEAL_RADIUS,
    sy0: 1,
    sz0: SEAL_RADIUS,
    p1: 4,
    p2: 0.95 + 0.3 * ant,
    ex0: p,
    ex1: ant,
    ex2: ch.enemy ? 1 : 0,
    tag: 4000 + tag,
  });

  const columnRadius = 1.25 - 0.4 * ant;
  kit.emit("columns", now, HOLD, ch.x, 0.06, ch.y, ch.teamColor, SUDO_APRICOT, {
    sx0: columnRadius,
    sy0: 8 + 3 * p + 2 * ant,
    sz0: columnRadius,
    ry: now * 0.34,
    p1: 1,
    p2: 0.45 + 0.4 * p + 0.6 * ant,
    p3: Math.max(p, ant),
    tag: 4100 + tag,
  });

  const ribbonRadius = 1.15 - 0.25 * ant;
  kit.emit("spirals", now, HOLD, ch.x, 0.1, ch.y, ch.teamColor, SUDO_APRICOT, {
    sx0: ribbonRadius,
    sy0: 0.7 + 3.4 * p + 1.2 * ant,
    sz0: ribbonRadius,
    ry: now * (1.2 + 1.6 * p + 5 * ant),
    p1: 3,
    p2: 1.1 + 0.2 * ant,
    p3: STROKE.ribbon,
    tag: 4200 + tag,
  });

  const crownSize = 0.42 + 0.1 * p + 0.1 * ant;
  kit.emit("spinners", now, HOLD, crown.x, crown.y, crown.z, ch.teamColor, SUDO_APRICOT, {
    sx0: crownSize,
    sy0: 0.85,
    sz0: crownSize,
    ry: now * (2.6 + 3.8 * p + 5 * ant),
    p1: now * (1.2 + 1.8 * p),
    p2: 1.2 + 0.3 * ant,
    p3: 1,
    ex0: 0.5,
    tag: 4300 + tag,
  });

  if (mote) {
    const a = Math.random() * Math.PI * 2;
    const rr = 0.9 + Math.random() * 0.8;
    kit.sparks.emit(
      now,
      ant > 0 ? SparkKind.Streak : SparkKind.Diamond,
      ch.x + Math.cos(a) * rr,
      0.3 + Math.random() * 1.6,
      ch.y + Math.sin(a) * rr,
      0,
      2.2 + 2 * p + 5 * ant + Math.random() * 1.5,
      0,
      Math.random() < 0.4 ? SUDO_APRICOT : ch.teamColor,
      0.1 + Math.random() * 0.08,
      1.0 + Math.random() * 0.4,
      1.6,
      { gravity: -0.9, drag: 0.45 },
    );
  }
  kit.lights.hold(now, 4000 + tag, ch.x, 1.45, ch.y, ch.teamColor, 2.6, 1.0 + 0.5 * p + 0.6 * ant, 0.09, 4);
}

/** The warp: she leaves. A line up out of the column, a flash at her chest, then the seal fading where she stood. */
export function uplinkDepart(kit: FxKit, now: number, x: number, y: number, teamHex: number): void {
  kit.emit("lances", now, 0.32, x, 0.2, y, teamHex, SUDO_APRICOT, {
    sx0: 1.3,
    sy0: 1.3,
    sz0: 4,
    sz1: 15,
    rx: -Math.PI / 2,
    p1: 1,
    p2: 1.2,
    easePower: 4,
  });
  kit.emit("columns", now, 0.4, x, 0.05, y, teamHex, SUDO_APRICOT, {
    sx0: 0.9,
    sy0: 10,
    sz0: 0.9,
    sx1: 0.3,
    sy1: 13,
    sz1: 0.3,
    p1: 2,
    p2: 1.1,
    p3: 1,
  });
  kit.sparks.starFlare(now, x, 1.3, y, CORE_WHITE, 1.8, 0.14, 2.5);
  aftermath(kit, now, x, y, teamHex, 4, 1);
  for (let i = 0; i < kit.scaledCount(14); i++) {
    const a = Math.random() * Math.PI * 2;
    const rr = Math.random() * 0.8;
    kit.sparks.emit(now, SparkKind.Streak, x + Math.cos(a) * rr, 0.4 + Math.random() * 1.6, y + Math.sin(a) * rr, 0, 9 + Math.random() * 6, 0, i % 3 === 0 ? SUDO_APRICOT : teamHex, 0.08, 0.3 + Math.random() * 0.15, 1.6, {
      gravity: 0,
      stretch: 6,
    });
  }
  kit.lights.burst(now, x, 1.6, y, teamHex, 2.8, 2.0, 0.4, 0.015, 4);
}

/** She arrives (base pad after an Uplink, or re-entry): a line comes down, the paw seal marks the spot, one ribbon unwinds. */
export function uplinkArrive(kit: FxKit, now: number, x: number, y: number, teamHex: number): void {
  kit.emit("lances", now, 0.3, x, 14, y, teamHex, SUDO_APRICOT, {
    sx0: 1.3,
    sy0: 1.3,
    sz0: 14,
    rx: Math.PI / 2,
    p1: 1,
    p2: 1.2,
  });
  kit.emit("columns", now, 0.5, x, 0.05, y, teamHex, SUDO_APRICOT, {
    sx0: 0.5,
    sy0: 12,
    sz0: 0.5,
    sx1: 1.2,
    sy1: 9,
    sz1: 1.2,
    p1: 2,
    p2: 1.0,
    p3: 1,
  });
  kit.emit("spirals", now + 0.06, 0.8, x, 0.1, y, teamHex, SUDO_APRICOT, {
    sx0: 0.9,
    sy0: 3.6,
    sz0: 0.9,
    sx1: 1.5,
    sy1: 2.2,
    sz1: 1.5,
    vry: -3,
    p1: 4,
    p2: 1.1,
    p3: STROKE.sweep,
  });
  kit.sparks.starFlare(now + 0.05, x, 1.3, y, CORE_WHITE, 1.6, 0.14, 2.5);
  aftermath(kit, now + 0.05, x, y, teamHex, 5, 1);
  kit.lights.burst(now, x, 1.4, y, teamHex, 2.8, 2.0, 0.6, 0.02, 4);
}

/** The channel was cut: the seal breaks in the break colour. */
export function uplinkBreak(kit: FxKit, now: number, x: number, y: number, teamHex: number): void {
  kit.emit("seals", now, 0.52, x, 0.095, y, BREAK_RED, teamHex, {
    sx0: SEAL_RADIUS,
    sy0: 1,
    sz0: SEAL_RADIUS,
    sx1: SEAL_RADIUS * 1.15,
    sz1: SEAL_RADIUS * 1.15,
    p1: 5,
    p2: 1.0,
    p3: 1,
    ex0: 2,
  });
  kit.sparks.burst(now, x, 1.1, y, BREAK_RED, teamHex, kit.scaledCount(12), 7.5, undefined, 1.0, 1.6);
  kit.lights.burst(now, x, 1.0, y, BREAK_RED, 2.4, 1.2, 0.34, 0.015, 2);
}

/** What stays on the ground for a second: the seal of the given kind fading, embers rising from it. */
function aftermath(kit: FxKit, now: number, x: number, y: number, teamHex: number, sealMode: 4 | 5, sealKind: number): void {
  kit.emit("seals", now, 1.1, x, 0.092, y, teamHex, SUDO_APRICOT, {
    sx0: SEAL_RADIUS,
    sy0: 1,
    sz0: SEAL_RADIUS,
    sx1: SEAL_RADIUS * 1.06,
    sz1: SEAL_RADIUS * 1.06,
    p1: sealMode,
    p2: 0.9,
    p3: 1,
    ex0: sealKind,
  });
  kit.sparks.embers(now, x, y, SEAL_RADIUS * 0.9, teamHex, SUDO_APRICOT, kit.scaledCount(12), 1.3, 0.2);
}
