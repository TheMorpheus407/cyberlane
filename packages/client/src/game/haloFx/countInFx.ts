// The part of every wind-up that is on HALO himself. The game's telegraph (the pink area on the road) says where
// a cast will land; it is large and bright, and the kit's own anticipation beside it has to say who is casting:
// a silver point at the mic's head, rings closing on it, a ring closing on the floor under him, and the ribbon
// his mic leaves through the gesture of the cast clip. It also moves a release to where the mic's head really is.
import type { CastKind } from "../figureFx/types.ts";
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { groundRings, HALO_COBALT, HALO_SILVER, standingRings } from "./draw.ts";
import { micHeadOf, swingRibbon } from "./micFx.ts";
import { RING } from "./shaders.ts";

/**
 * How long past the release the mic is still swinging in each cast clip, seconds, and the ribbon's width.
 * The clips put their `cast` marker on the release: the cone's sweep runs on for 0.17 s, the encore's arm is held
 * up for 0.4 s, the others arrive on the marker.
 */
export const GESTURE: Readonly<Record<CastKind, readonly [after: number, width: number] | null>> = {
  line: [0.1, 0.3],
  cone: [0.2, 0.42],
  circle: [0.06, 0.3],
  target: [0.1, 0.26],
  self: [0.4, 0.36],
  move: null,
};

export function countIn(kit: FxKit, now: number, c: CastShape, kind: CastKind, ultimate: boolean): void {
  const gesture = ultimate ? GESTURE.self : GESTURE[kind];
  if (!gesture) return;
  swingRibbon(c.unitId, now, c.windup + gesture[0], gesture[1]);
  kit.sparks.starFlare(now, c.mx, c.mh, c.my, HALO_SILVER, 0.75, c.windup + 0.04, 2.4);
  standingRings(kit, now, c.windup + 0.04, c.mx, c.mh, c.my, c.yaw, 0.85, c.teamHex, { mode: RING.closing, count: 3, weight: 1.3, hdr: 1.5 });
  groundRings(kit, now, c.windup + 0.06, c.ox, c.oy, 1.45, c.teamHex, { mode: RING.closing, count: 2, weight: 1.2, hdr: 1.35, gapAt: c.yaw });
  kit.lights.burst(now, c.mx, c.mh, c.my, HALO_COBALT, 2.6, 1.5, c.windup + 0.1, c.windup * 0.6, 3);
}

/** The cast with its muzzle moved to where the mic's head is now (it has travelled since the key press). */
export function atMic(c: CastShape, now: number): CastShape {
  const head = micHeadOf(c.unitId, now);
  return head ? { ...c, mx: head.x, mh: head.y, my: head.z } : c;
}
