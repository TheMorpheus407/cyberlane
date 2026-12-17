// OPAL's targeted cast, dash and self cast. Targeted: "a frozen single-arm perfume presentation": a hairline
// from the atomiser to the target and an oval mirror frame that closes on it through the wind-up and snaps shut
// at the release. Dash: "an eerily upright floating hover-glide": she lifts a hand's width, leaves a mirror image
// where she stood and a ribbon along the way. Self cast and ultimate: "both arms lifted into a symmetrical oval
// mirror framing her tall opal crest": the tall oval mirror stands behind her.
import type * as THREE from "three";
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { CAMERA_LEAN, GROUND, ICE, LILAC, LINE, mist, ovalFrame, PEARL, POOL } from "./pools.ts";

const WHITE = 0xffffff;
const BODY = 1.15;
/** How long the dash's picture stands after the wind-up; the glide itself is over in a tenth of a second. */
const GLIDE_HOLD = 0.5;
/** Centre height of the tall mirror; leaned toward the camera it frames her from boots to crest. */
const MIRROR_CENTRE = 1.3;

export function targetAnticipation(fx: FxKit, now: number, c: CastShape): void {
  const dist = Math.hypot(c.ax - c.mx, c.ay - c.my);
  fx.emit(POOL.ribbon, now, c.windup + 0.12, c.mx, c.mh, c.my, c.teamHex, LILAC, {
    sx0: 0.07,
    sy0: 1,
    sz0: Math.max(0.5, dist - 0.4),
    ry: Math.atan2(c.ax - c.mx, c.ay - c.my),
    p1: 0.0,
    p2: 1.3,
    p3: LINE.drawn,
    ex0: 0.4,
    ex1: 1,
  });
  ovalFrame(fx, now, c.windup + 0.04, c.ax, BODY - 0.1, c.ay, 0, 1.6, 0.98, c.teamHex, { rx: CAMERA_LEAN, p1: 0.1, easePower: 1.2, ex0: 0.55 });
  fx.lights.burst(now, c.ax, BODY, c.ay, PEARL, 2.2, 0.8, c.windup + 0.1, c.windup * 0.8, 2);
}

export function targetRelease(fx: FxKit, now: number, c: CastShape): void {
  ovalFrame(fx, now, 0.34, c.ax, BODY - 0.1, c.ay, 0, 0.98, 0.88, c.teamHex, { rx: CAMERA_LEAN, p2: 1.9, ex0: 0.6 });
  fx.emit(POOL.mirror, now, 0.3, c.ax, BODY, c.ay, c.teamHex, LILAC, { sx0: 1.04, sx1: 0.9, rx: CAMERA_LEAN, p2: 1.3, ex0: 0.34 });
  fx.sparks.starFlare(now, c.ax, BODY + 0.5, c.ay, WHITE, 0.5, 0.12, 1.8);
  mist(fx, now, c.ax, BODY, c.ay, 0, 0, 6, 0.9, 0.7);
  fx.lights.burst(now, c.ax, BODY, c.ay, PEARL, 2.8, 1.6, 0.34, 0.015, 4);
  fx.kick(c.unitId, c.ux, c.uy, 3, 100);
}

export function dashAnticipation(fx: FxKit, now: number, c: CastShape, dashLen: number, sourceRoot: THREE.Object3D | null | undefined): void {
  const life = c.windup + GLIDE_HOLD;
  // Upright: she rises, she does not lean.
  fx.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, lift: 0.14, life: c.windup + 0.4, attack: 0.3 });
  fx.kick(c.unitId, c.ux, c.uy, 2.5, 100);
  fx.ghosts.capture(now, sourceRoot, PEARL, LILAC, life, 1.2);
  ovalFrame(fx, now, life, c.ox, MIRROR_CENTRE - 0.1, c.oy - 0.3, 0, 0.9, 1.3, c.teamHex, { rx: CAMERA_LEAN, p1: 0.2, p2: 1.3 });
  fx.emit(POOL.ground, now, life, c.ox + c.ux * dashLen, 0.09, c.oy + c.uy * dashLen, c.teamHex, LILAC, { sx0: 0.5, sy0: 1, sz0: 0.5, sx1: 0.75, sz1: 0.75, p1: GROUND.mist, p2: 1.0, ex1: 0.4 });
  fx.lights.burst(now, c.ox, BODY, c.oy, PEARL, 2.2, 1.2, life, 0.02, 3);
}

export function dashRelease(fx: FxKit, now: number, c: CastShape, dashLen: number, sourceRoot: THREE.Object3D | null | undefined): void {
  // The second image, taken as she leaves.
  fx.ghosts.capture(now, sourceRoot, PEARL, ICE, GLIDE_HOLD * 0.8, 1.0);
  for (const [side, width, delay] of [
    [1, 0.16, 0],
    [-1, 0.1, 0.03],
  ] as const) {
    fx.emit(POOL.ribbon, now + delay, GLIDE_HOLD, c.ox, 0.9 + 0.3 * (side > 0 ? 1 : 0), c.oy, c.teamHex, LILAC, {
      sx0: width * side,
      sy0: 1,
      sz0: dashLen * 0.95,
      ry: c.yaw,
      p1: 0.0,
      p2: 1.1,
      p3: LINE.drawn,
      ex0: 0.25,
      ex1: 1,
      ex2: 1,
    });
  }
  fx.lights.burst(now, c.ox + c.ux * dashLen * 0.6, 0.9, c.oy + c.uy * dashLen * 0.6, PEARL, 2.2, 1.1, GLIDE_HOLD, 0.03, 3);
}

/** Every frame she moves at dash speed: mist hangs where she passed. */
export function dashFrame(fx: FxKit, now: number, unitId: number, x: number, y: number, ux: number, uy: number, emit: boolean): void {
  fx.lights.hold(now, 3000 + unitId, x, BODY, y, PEARL, 2.2, 1.0, 0.1, 2);
  if (emit) mist(fx, now, x - ux * 0.4, 0.9, y - uy * 0.4, -ux * 0.8, -uy * 0.8, 2, 0.5, 0.6);
}

/** The mirror stands on the far side of her from the match camera (which looks toward -z), facing it. */
function tallMirror(fx: FxKit, now: number, life: number, x: number, y: number, from: number, to: number, teamHex: number, glass: number): void {
  ovalFrame(fx, now, life, x, MIRROR_CENTRE, y - 0.55, 0, from, to, teamHex, { rx: CAMERA_LEAN, p1: 0.05, p2: 1.9, ex0: 0.3, ex2: 1, easePower: 2.6 });
  fx.emit(POOL.mirror, now, life, x, MIRROR_CENTRE, y - 0.56, teamHex, LILAC, { sx0: from * 0.94, sx1: to * 0.94, rx: CAMERA_LEAN, p2: 1.6, ex0: glass, easePower: 2.6 });
}

export function selfAnticipation(fx: FxKit, now: number, c: CastShape, ultimate: boolean): void {
  const size = ultimate ? 1.9 : 1.5;
  tallMirror(fx, now, c.windup + 0.55, c.ox, c.oy, size * 0.6, size, c.teamHex, ultimate ? 0.6 : 0.36);
  fx.motion.push(c.unitId, now, { dirX: 0, dirZ: 1, lift: ultimate ? 0.16 : 0.08, life: c.windup + 0.45, attack: 0.5 });
  fx.emit(POOL.ground, now, c.windup + 0.4, c.ox, 0.09, c.oy, c.teamHex, LILAC, { sx0: 0.6, sy0: 1, sz0: 0.6, sx1: 1.5, sz1: 1.5, p1: GROUND.seal, p2: 1.0, easePower: 2 });
  fx.lights.burst(now, c.ox, 1.6, c.oy, PEARL, 2.8, ultimate ? 1.6 : 1.1, c.windup + 0.3, c.windup, 3);
}

export function selfRelease(fx: FxKit, now: number, c: CastShape, ultimate: boolean): void {
  fx.sparks.starFlare(now, c.ox, 2.05, c.oy, WHITE, ultimate ? 1.6 : 0.9, 0.16, 2.2);
  ovalFrame(fx, now, 0.5, c.ox, MIRROR_CENTRE, c.oy - 0.5, 0, 1.5, ultimate ? 2.5 : 1.9, c.teamHex, { rx: CAMERA_LEAN, p1: 0.6, p2: 1.1, ex0: 0.6 });
  mist(fx, now, c.ox, 1.6, c.oy, 0, 0, ultimate ? 14 : 7, 1.6, 1.0);
  if (!ultimate) return;
  const radius = Math.max(3, c.radius);
  // The announcement on the road: the area's rim, then a second rim that walks out to it.
  fx.emit(POOL.ground, now, 1.3, c.ox, 0.092, c.oy, c.teamHex, LILAC, { sx0: radius, sy0: 1, sz0: radius, p1: GROUND.seal, p2: 1.3, ex1: 0.6 });
  fx.emit(POOL.ground, now, 0.6, c.ox, 0.094, c.oy, c.teamHex, LILAC, { sx0: 1.2, sy0: 1, sz0: 1.2, sx1: radius, sz1: radius, p1: GROUND.mist, p2: 1.2, easePower: 2.4 });
  // Facets rise out of the area: six tall shards of the mirror, evenly spaced, perfectly symmetric.
  for (let i = 0; i < 6; i++) {
    const a = (i / 6) * Math.PI * 2 + Math.PI / 6;
    fx.sparks.emit(now, SparkKind.Diamond, c.ox + Math.sin(a) * radius * 0.7, 0.4, c.oy + Math.cos(a) * radius * 0.7, 0, 2.6, 0, i % 2 === 0 ? PEARL : ICE, 0.3, 0.9, 1.8, { gravity: 1.5, drag: 0.8, vRot: 1.2 });
  }
  fx.lights.burst(now, c.ox, 1.4, c.oy, PEARL, Math.max(4, radius), 2.4, 0.7, 0.02, 5);
  fx.kick(c.unitId, 0, 1, 5, 150);
  fx.triggerHitStop(c.unitId, now, 0.05);
}
