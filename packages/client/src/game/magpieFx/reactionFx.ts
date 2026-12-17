// What happens to MAGPIE and around her rather than what she casts: a Program of hers hitting, taking a hit,
// a kill ("Ooh, is that yours? Not anymore."), dying ("Worth it!"), and her Uplink, for which DOLORES is the mast.
// The figure concerned stays the easiest thing to find: marks lie on the road and are open in the middle.
import type * as THREE from "three";
import type { BoneWorld } from "../heroFx/heroKit.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import type { ActiveUplinkChannel, UplinkTransition } from "../uplinkState.ts";
import { plate } from "./castFx.ts";
import { GROUND, POOL, RUST, SPARK_YELLOW, STEEL, WELD_WHITE } from "./palette.ts";
import { aimOf, chips, gearFlash, mark, ROAD, weldGlare, weldSparks } from "./scrap.ts";

/** Per-target contact of one of her Programs: a gear bites, sparks and chips fly on; an ultimate also cracks the road. */
export function programHit(fx: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, shapeKind: string | undefined, ultimate: boolean): void {
  const { ux, uy, yaw } = aimOf(dx, dy);
  const heavy = ultimate || shapeKind === "circle";
  const size = heavy ? 1.25 : 1;
  gearFlash(fx, now, 0.28, tx - ux * 0.3, th, ty - uy * 0.3, teamHex, 0.3 * size, 0.9 * size, yaw, Math.PI * 0.36);
  weldGlare(fx, now, tx - ux * 0.3, th, ty - uy * 0.3, 0.8 * size);
  weldSparks(fx, now, tx, th, ty, ux, 0.7, uy, heavy ? 14 : 9, 8.5, 0.7);
  chips(fx, now, tx, th, ty, ux, 0.6, uy, heavy ? 6 : 4, 5, teamHex);
  if (ultimate) mark(fx, now, 1.0, tx, ty, teamHex, GROUND.crater, 0.9, 0.9, Math.random() * Math.PI * 2);
  fx.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.24 : 0.14, lift: heavy ? 0.12 : 0, tilt: heavy ? 0.2 : 0.12, life: 0.3, attack: 0.2 });
  fx.triggerHitStop(targetId, now, heavy ? 0.055 : 0.04);
}

/** A hit on her from (`dx`, `dy`): it rings off DOLORES. Sparks glance away, a gear in the attacker's colour marks the side. */
export function takeHit(fx: FxKit, now: number, unitId: number, sx: number, sh: number, sy: number, dx: number, dy: number, attackerHex: number, heavy: boolean): void {
  const { ux, uy, yaw } = aimOf(dx, dy);
  const ix = sx - ux * 0.75;
  const iy = sy - uy * 0.75;
  fx.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.16 : 0.09, life: 0.26, attack: 0.2 });
  gearFlash(fx, now, 0.22, ix, sh, iy, attackerHex, 0.25, heavy ? 0.8 : 0.6, yaw, Math.PI / 2);
  fx.sparks.starFlare(now, ix, sh, iy, WELD_WHITE, heavy ? 0.7 : 0.5, 0.09, 2.2);
  for (const side of [1, -1]) weldSparks(fx, now, ix, sh, iy, uy * side - ux * 0.3, 0.5, -ux * side - uy * 0.3, heavy ? 5 : 3, 7, 0.35);
  fx.lights.burst(now, ix, sh, iy, attackerHex, 2.0, heavy ? 1.3 : 1.0, 0.26, 0.012, 3);
}

/** A kill of hers at the victim's place: a hex nut stamped on the road, and the shiny bits that are hers now. */
export function kill(fx: FxKit, now: number, vx: number, vy: number, teamHex: number): void {
  mark(fx, now, 1.9, vx, vy, teamHex, GROUND.nut, 1.6, 1.6, 0.3);
  gearFlash(fx, now, 0.4, vx, 0.3, vy, teamHex, 0.5, 1.9, 0, 0, 3);
  for (let i = 0; i < 5; i++) {
    const a = (i / 5) * Math.PI * 2 + 0.4;
    fx.sparks.starFlare(now + 0.12 + i * 0.09, vx + Math.cos(a) * 0.7, 0.7 + i * 0.28, vy + Math.sin(a) * 0.5, i % 2 === 0 ? STEEL : SPARK_YELLOW, 0.5, 0.22, 2.4);
  }
  fx.sparks.embers(now + 0.1, vx, vy, 1.0, SPARK_YELLOW, STEEL, fx.scaledCount(8), 1.1, 0.3);
  fx.lights.burst(now, vx, 0.8, vy, SPARK_YELLOW, 3.0, 1.6, 0.6, 0.02, 4);
}

/** Her death: DOLORES shorts out. Sparks in fits, plates and chips scattered, a wrecked gear around where she lies. */
export function death(fx: FxKit, now: number, sx: number, sy: number, teamHex: number): void {
  mark(fx, now, 2.4, sx, sy, teamHex, GROUND.wreck, 2.1, 2.1, Math.random() * Math.PI * 2);
  for (let i = 0; i < 4; i++) {
    const at = now + i * 0.16 + Math.random() * 0.05;
    const a = Math.random() * Math.PI * 2;
    weldGlare(fx, at, sx + Math.cos(a) * 0.4, 0.5 + Math.random() * 0.5, sy + Math.sin(a) * 0.4, 0.5, 0.07);
    weldSparks(fx, at, sx, 0.6, sy, Math.cos(a), 1.2, Math.sin(a), 6, 6, 0.9);
  }
  for (let i = 0; i < 5; i++) {
    const a = (i / 5) * Math.PI * 2 + 0.7;
    plate(fx, now + 0.05 + i * 0.03, 0.9, sx + Math.sin(a) * 1.35, sy + Math.cos(a) * 1.35, teamHex, a, 0.45 + Math.random() * 0.35, 0.4, 0.7);
  }
  chips(fx, now, sx, 0.7, sy, 0, 1.2, 0, 12, 5.5, teamHex, 1.4);
  fx.lights.burst(now, sx, 0.8, sy, RUST, 3.2, 1.8, 0.7, 0.015, 4);
}

/** Arrival (teleport or re-entry): she comes down hard. A small crater, a gear off the road, sparks. */
export function arrive(fx: FxKit, now: number, x: number, y: number, teamHex: number): void {
  mark(fx, now, 1.3, x, y, teamHex, GROUND.crater, 1.5, 1.5, Math.random() * Math.PI * 2);
  gearFlash(fx, now, 0.36, x, 0.25, y, teamHex, 0.5, 1.8, 0, 0, 4);
  weldGlare(fx, now, x, 0.4, y, 1.0, 0.13);
  weldSparks(fx, now, x, 0.2, y, 0, 1.5, 0, 16, 8, 1.2);
  chips(fx, now, x, 0.3, y, 0, 1.3, 0, 7, 5.5, teamHex, 1.3);
  fx.lights.burst(now, x, 0.7, y, RUST, 3.0, 1.7, 0.45, 0.012, 4);
}

export function uplinkMoteInterval(progress: number, anticipation: number): number {
  return 0.34 - 0.2 * progress - 0.08 * anticipation;
}

/**
 * Her Uplink while it runs: a gear on the road whose teeth light up clockwise with the channel (the count a
 * player reads), and DOLORES held out as the mast, sparking harder as the lock nears.
 */
export function uplinkChannel(fx: FxKit, now: number, ch: ActiveUplinkChannel, boneWorld: BoneWorld, mote: boolean, scratch: THREE.Vector3): void {
  fx.emit(POOL.ground, now, 0.12, ch.x, ROAD, ch.y, ch.teamColor, RUST, {
    sx0: 1.7,
    sy0: 1,
    sz0: 1.7,
    p1: GROUND.gearClock,
    p2: 1.1 + 0.3 * ch.anticipation,
    p3: 0,
    ex0: ch.progress,
    ex1: ch.anticipation,
    ex2: ch.enemy ? 1 : 0,
    tag: 5000 + ch.unitId,
  });
  // The mast is DOLORES's fist; until the figure is drawn, a point above her.
  const mast = boneWorld(ch.unitId, "socket_hand_r", scratch) ? scratch : scratch.set(ch.x, 1.9, ch.y);
  fx.lights.hold(now, 5000 + ch.unitId, mast.x, mast.y, mast.z, RUST, 2.4, 0.6 + 0.8 * ch.progress + 0.6 * ch.anticipation, 0.1, 2);
  if (!mote) return;
  fx.sparks.starFlare(now, mast.x, mast.y + 0.1, mast.z, SPARK_YELLOW, 0.3 + 0.4 * ch.anticipation, 0.07, 2.2);
  weldSparks(fx, now, mast.x, mast.y, mast.z, 0, 0.6 + ch.anticipation, 0, 2 + Math.round(3 * ch.anticipation), 4 + 3 * ch.anticipation, 0.9);
}

export function uplinkTransition(fx: FxKit, now: number, tr: UplinkTransition): void {
  if (tr.kind === "arrive") {
    arrive(fx, now, tr.x, tr.y, tr.teamColor);
  } else if (tr.kind === "depart") {
    // The crane hook takes her: plates jump in a ring, one long spark column, a gear left spinning down.
    for (let i = 0; i < 6; i++) {
      const a = (i / 6) * Math.PI * 2;
      plate(fx, now + i * 0.01, 0.5, tr.x + Math.sin(a) * 1.2, tr.y + Math.cos(a) * 1.2, tr.teamColor, a, 0.9, 0.45, 0.25);
    }
    gearFlash(fx, now, 0.5, tr.x, 0.2, tr.y, tr.teamColor, 1.6, 0.4, 0, 0, 12);
    weldGlare(fx, now, tr.x, 1.4, tr.y, 1.2, 0.14);
    weldSparks(fx, now, tr.x, 1.0, tr.y, 0, 3, 0, 22, 12, 0.5);
  } else {
    // Broken off: the gear falls apart, a few chips.
    mark(fx, now, 0.9, tr.x, tr.y, tr.teamColor, GROUND.wreck, 1.7, 1.7, Math.random() * Math.PI * 2);
    chips(fx, now, tr.x, 0.4, tr.y, 0, 1, 0, 6, 4, tr.teamColor, 1.3);
  }
}
