// HUSH's targeted casts: he bows politely while the emitter locks. A rectangular frame closes on the target and
// five lights count in above it; on the release the frame is stamped shut.
import type { FxKit } from "../sudoFx/fxKit.ts";
import type { CastShape } from "../sudoFx/castShape.ts";
import { flameRow } from "./layout.ts";
import { HUSH_BONE, HUSH_CANDLE, PLATE, SLAB } from "./palette.ts";
import { candleLight, chips, embers, flames, standing } from "./shapes.ts";

const LOCK_W = 1.25;
const LOCK_H = 2.0;

/** Key press to release: the frame closes from wide to exact, the five lights light one after the other. */
export function targetAnticipation(fx: FxKit, now: number, c: CastShape): void {
  standing(fx, now, c.windup + 0.03, c.ax, 0.05, c.ay, LOCK_W * 1.6, LOCK_H * 1.25, c.yaw, c.teamHex, 1 / 1.6, { p1: SLAB.frame, ex0: 0.1, easePower: 2.4 });
  flames(fx, now, flameRow(c.ax, c.ay, 1, 0, 0.3), c.teamHex, { height: 0.36, base: LOCK_H + 0.42, life: c.windup + 0.3, lightOver: (c.windup / (c.windup + 0.3)) * 0.95, lightOrder: "inOrder", outFrom: 0.9 });
  // The bow: his upper body tips toward the target for the length of the lock and straightens with the release.
  fx.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, tilt: 0.1, life: c.windup + 0.16, attack: 0.6 });
  fx.lights.burst(now, c.ax, 1.4, c.ay, HUSH_CANDLE, 2.4, 0.9, c.windup + 0.1, c.windup * 0.9, 2);
  fx.emit("hushPanels", now, c.windup + 0.03, c.mx, c.mh - 0.25, c.my, c.teamHex, HUSH_BONE, { sx0: 0.5, sy0: 0.5, sz0: 1, sx1: 0.32, sy1: 0.32, p1: SLAB.frame, ex0: 0.06, p2: 1.1 });
}

export function targetRelease(fx: FxKit, now: number, c: CastShape): void {
  const dist = Math.hypot(c.ax - c.ox, c.ay - c.oy);
  fx.kick(c.unitId, c.ux, c.uy, 3.6, 100);
  fx.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.05, tilt: 0.03, life: 0.34, attack: 0.15 });

  // Stamped shut: the frame flashes at its exact size and the grille drops into it.
  standing(fx, now, 0.4, c.ax, 0.05, c.ay, LOCK_W, LOCK_H, c.yaw, c.teamHex, 1.05, { p1: SLAB.frame, ex0: 0.1, ex3: 1, p2: 1.3, easePower: 3 });
  standing(fx, now, 0.32, c.ax, 0.3, c.ay, LOCK_W * 0.8, LOCK_H * 0.72, c.yaw, c.teamHex, 1.0, { p1: SLAB.grille, ex0: 0.2, ex1: 1, ex3: 1 });
  fx.emit("hushPlates", now, 0.9, c.ax, 0.09, c.ay, c.teamHex, HUSH_BONE, { sx0: 1.9, sy0: 1, sz0: 1.9, ry: c.yaw, p1: PLATE.stamp, p2: 1.25, ex0: 0.27, ex3: 1 });
  // The connection: a narrow lane on the road from him to the target for the moment of the release.
  if (dist > 1.6) {
    fx.emit("hushPlates", now, 0.4, (c.ox + c.ax) / 2, 0.088, (c.oy + c.ay) / 2, c.teamHex, HUSH_BONE, { sx0: 0.34, sy0: 1, sz0: dist - 1.4, ry: c.yaw, p1: PLATE.lane, p2: 1.1, ex0: 9 });
  }
  chips(fx, now, c.ax, 1.1, c.ay, c.ux, c.uy, 9, c.teamHex, 4.5);
  embers(fx, now + 0.08, c.ax, c.ay, 0.9, 6, c.teamHex, 1.0, 0.5);
  candleLight(fx, now, c.ax, 1.2, c.ay, 3.0, 2.0, 0.4, 0.012, 4);
  candleLight(fx, now, c.mx, c.mh, c.my, 2.2, 1.2, 0.26, 0.012, 2);
}
