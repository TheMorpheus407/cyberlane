// HUSH's cone casts: his crossed forearms part like bronze doors. Two door leaves hinged at him stand crossed in
// front of him while he crosses his arms, swing open to the two edges of the cone as he parts them, run a little
// past, settle back and stand. A leaf is frame and rails, open between them, so whoever stands in the cone stays
// readable; the sector on the road is laid in thresholds like steps.
import type { FxKit } from "../sudoFx/fxKit.ts";
import type { CastShape } from "../sudoFx/castShape.ts";
import { leafSwing } from "./layout.ts";
import { HUSH_BONE, HUSH_CANDLE, PLATE, SLAB } from "./palette.ts";
import { candleLight, chips, dust, embers } from "./shapes.ts";

/** His clip crosses the forearms 0.15 s before it parts them: the leaves take that long to swing, at most. */
const SWING = 0.15;
/** Past the edge of the cone by this much (radians), then back in `SETTLE` seconds, then standing. */
const OVERSHOOT = 0.1;
const SETTLE = 0.09;
const STAND_OPEN = 0.36;
const LEAF_HEIGHT = 1.9;

function sector(fx: FxKit, now: number, c: CastShape, life: number, intensity: number): void {
  const reach = Math.max(1.5, c.radius);
  fx.emit("hushPlates", now, life, c.ox, 0.088, c.oy, c.teamHex, HUSH_BONE, { sx0: reach * 2, sy0: 1, sz0: reach * 2, ry: c.yaw, p1: PLATE.sector, p2: intensity, ex0: (c.angleDeg * Math.PI) / 360 });
}

/** One phase of a leaf: it starts at `yaw` and turns by `turn` radians over its life. */
function leaf(fx: FxKit, now: number, life: number, c: CastShape, length: number, yaw: number, turn: number): void {
  fx.emit("hushLeaves", now, life, c.ox + c.ux * 0.35, 0.02, c.oy + c.uy * 0.35, c.teamHex, HUSH_BONE, { sx0: length, sy0: LEAF_HEIGHT, sz0: 1, ry: yaw, vry: turn / life, p1: SLAB.door, p2: 1.2 });
}

/**
 * Key press: the sector at its exact size; the leaves stand crossed until `SWING` before the release, then swing
 * so that they are open exactly on the release. A wind-up shorter than the swing swings from the key press.
 */
export function coneAnticipation(fx: FxKit, now: number, c: CastShape): void {
  sector(fx, now, c, c.windup + 0.1, 0.85);
  const reach = Math.max(1.5, c.radius) * 0.94;
  const half = (c.angleDeg * Math.PI) / 360;
  const swingFor = Math.min(SWING, c.windup);
  const crossedFor = c.windup - swingFor;
  for (const side of [1, -1] as const) {
    const swing = leafSwing(c.yaw, half, side);
    const past = swing.to + side * OVERSHOOT;
    if (crossedFor > 0.02) leaf(fx, now, crossedFor, c, reach, swing.from, 0);
    fx.schedule(now + crossedFor, (at) => leaf(fx, at, swingFor, c, reach, swing.from, past - swing.from));
    fx.schedule(now + c.windup, (at) => leaf(fx, at, SETTLE, c, reach, past, swing.to - past));
    fx.schedule(now + c.windup + SETTLE, (at) => leaf(fx, at, STAND_OPEN, c, reach, swing.to, 0));
  }
  fx.lights.burst(now, c.ox + c.ux * 0.6, 1.2, c.oy + c.uy * 0.6, HUSH_CANDLE, 2.2, 0.8, c.windup + 0.1, c.windup * 0.8, 2);
}

/** The release: the doors are open. Light runs out along both leaves, the road answers inside the cone. */
export function coneRelease(fx: FxKit, now: number, c: CastShape): void {
  const reach = Math.max(1.5, c.radius);
  const half = (c.angleDeg * Math.PI) / 360;
  // He steps into the opening doors, a hand's width, and stands again.
  fx.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, slide: 0.08, tilt: 0.05, life: 0.42, attack: 0.2 });
  fx.kick(c.unitId, c.ux, c.uy, 4.0, 110);
  sector(fx, now, c, 0.75, 1.25);

  for (const side of [1, -1] as const) {
    const ex = Math.sin(c.yaw + side * half);
    const ez = Math.cos(c.yaw + side * half);
    candleLight(fx, now, c.ox + ex * reach * 0.6, 1.0, c.oy + ez * reach * 0.6, 2.6, 1.4, 0.45, 0.02, 2);
    chips(fx, now, c.ox + ex * reach * 0.8, 1.2, c.oy + ez * reach * 0.8, ex, ez, 4, c.teamHex, 3.5, 0.8);
  }
  chips(fx, now, c.ox + c.ux * reach * 0.5, 1.0, c.oy + c.uy * reach * 0.5, c.ux, c.uy, 8, c.teamHex, 5.5, 1.6);
  dust(fx, now, c.ox + c.ux * reach * 0.6, c.oy + c.uy * reach * 0.6, reach * 0.5, 8);
  embers(fx, now, c.ox + c.ux * reach * 0.6, c.oy + c.uy * reach * 0.6, reach * 0.45, 10, c.teamHex, 1.4, 0.3);
  candleLight(fx, now, c.ox + c.ux * 0.8, 1.2, c.oy + c.uy * 0.8, 3.2, 1.8, 0.36, 0.012, 4);
}
