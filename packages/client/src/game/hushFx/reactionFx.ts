// What happens to HUSH and around him outside his own casts: his Programs' hits, the guard slab when he is
// struck, the plaque over an opponent he has taken down ("Rest now. You will be back in a moment."), and his own
// fall ("Ah. My turn."). The kill and the death are quiet on purpose: lights going out, no burst.
import type { FxKit } from "../sudoFx/fxKit.ts";
import { aimOf, flameRow } from "./layout.ts";
import { HUSH_BONE, HUSH_CANDLE, PLATE, SLAB } from "./palette.ts";
import { candleLight, chips, dust, embers, flames, impactFlash, slab, standing } from "./shapes.ts";

/** Per-target contact of one of his Programs: the stamped rectangle, smaller than a basic finisher's; an ultimate adds a flame. */
export function programHit(fx: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, shapeKind: string | undefined, ultimate: boolean): void {
  const { ux, uy, yaw } = aimOf(dx, dy);
  // Area casts press down, everything else pushes along the cast.
  const down = shapeKind === "circle" || shapeKind === "nova";
  const w = down ? 1.3 : 1.0;
  const h = down ? 0.8 : 1.25;
  standing(fx, now, 0.3, tx - ux * 0.25, th - h * 0.5, ty - uy * 0.25, w * 1.25, h * 1.25, yaw, teamHex, 0.8, { p1: SLAB.frame, ex0: 0.09, ex3: 1, easePower: 4 });
  if (ultimate) {
    fx.emit("hushFlames", now, 0.6, tx, th + 0.95, ty, teamHex, HUSH_CANDLE, { sx0: 0.4, sy0: 0.55, sz0: 1, rx: -0.38, p2: 1.3, ex0: targetId * 0.61, ex2: 0.7 });
  }
  impactFlash(fx, now, tx - ux * 0.25, th, ty - uy * 0.25, ultimate ? 0.95 : 0.7);
  chips(fx, now, tx, th, ty, down ? 0 : ux, down ? 0 : uy, ultimate ? 9 : 6, teamHex, 4.2, down ? 2 : 0.9);
  embers(fx, now, tx, ty, 0.8, ultimate ? 8 : 5, teamHex, 1.3, 0.5);
  candleLight(fx, now, tx - ux * 0.25, th, ty - uy * 0.25, 2.6, ultimate ? 1.9 : 1.5, 0.32, 0.012, 4);
  fx.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: down ? 0.06 : 0.16, tilt: 0.1, life: 0.26, attack: 0.2 });
  fx.triggerHitStop(targetId, now, ultimate ? 0.055 : 0.04);
}

/**
 * He is struck: a slab stands for a moment between him and the blow, lit along its inlay in the attacker's colour,
 * and is taken down again. He himself barely gives: a heavy man is pushed a finger's width.
 */
export function takeHit(fx: FxKit, now: number, unitId: number, sx: number, sh: number, sy: number, dx: number, dy: number, attackerHex: number, heavy: boolean): void {
  const { ux, uy, yaw } = aimOf(dx, dy);
  const gx = sx - ux * 0.72;
  const gz = sy - uy * 0.72;
  const hgt = heavy ? 1.9 : 1.45;
  slab(fx, now, heavy ? 0.42 : 0.32, gx, 0.12, gz, heavy ? 1.25 : 1.0, hgt, 0.16, yaw, attackerHex, { sy0: hgt * 0.85, sy1: hgt, easePower: 4, ex2: 0.75, ex3: 1, p2: 1.15 });
  if (heavy) {
    fx.emit("hushPlates", now, 0.7, gx, 0.09, gz, attackerHex, HUSH_BONE, { sx0: 1.5, sy0: 1, sz0: 0.9, ry: yaw, p1: PLATE.crack, p2: 1.0, ex0: 0.22, ex1: 0.5 });
    dust(fx, now, gx, gz, 0.8, 5);
  }
  impactFlash(fx, now, gx, sh, gz, heavy ? 0.8 : 0.55);
  chips(fx, now, gx, sh, gz, -ux, -uy, heavy ? 7 : 4, attackerHex, 3.2, 1.3);
  embers(fx, now, gx, gz, 0.6, heavy ? 5 : 3, attackerHex, 1.1, 0.6);
  candleLight(fx, now, gx, sh, gz, 2.2, heavy ? 1.4 : 1.0, 0.28, 0.012, 2);
  fx.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.05 : 0.025, tilt: heavy ? 0.03 : 0.015, life: 0.3, attack: 0.18 });
}

/**
 * Kill: a plaque on the road where the opponent fell, five candles lit, and above it the five flames going out
 * one after the other. Low and calm, so the credit text over the spot stays readable.
 */
export function kill(fx: FxKit, now: number, vx: number, vy: number, teamHex: number): void {
  const life = 1.9;
  fx.emit("hushPlates", now, life, vx, 0.09, vy + 0.2, teamHex, HUSH_BONE, { sx0: 3.2, sy0: 1, sz0: 1.15, p1: PLATE.plaque, p2: 1.2, ex0: 5, ex1: 0 });
  flames(fx, now, flameRow(vx, vy - 0.75, 1, 0, 0.56), teamHex, { height: 0.62, base: 0.08, life, lightOver: 0, outFrom: 0.2, outOver: 0.55, outOrder: "inOrder" });
  embers(fx, now + 0.4, vx, vy - 0.6, 1.3, 8, teamHex, 1.8, 0.5);
  candleLight(fx, now, vx, 0.9, vy - 0.3, 3.2, 1.3, life * 0.8, 0.08, 3);
}

/**
 * His own fall: a headstone-high slab stands up behind where he lies and his five lights go out together, from the
 * outside in. The road mark starts outside the lying figure.
 */
export function death(fx: FxKit, now: number, sx: number, sy: number, teamHex: number): void {
  const life = 2.2;
  slab(fx, now, life, sx, 0.02, sy - 1.35, 1.5, 1.7, 0.3, 0, teamHex, { sy0: 0.1, sy1: 1.7, easePower: 3, p2: 1.0 });
  flames(fx, now, flameRow(sx, sy - 1.3, 1, 0, 0.3), teamHex, { height: 0.42, base: 1.76, life, lightOver: 0, outFrom: 0.3, outOver: 0.4, outOrder: "outsideIn" });
  fx.emit("hushPlates", now, life, sx, 0.09, sy + 1.25, teamHex, HUSH_BONE, { sx0: 3.0, sy0: 1, sz0: 1.0, p1: PLATE.plaque, p2: 1.0, ex0: 5, ex1: 0 });
  embers(fx, now + 0.3, sx, sy - 1.2, 1.0, 9, teamHex, 2.0, 1.2);
  candleLight(fx, now, sx, 1.2, sy - 0.8, 3.4, 1.2, life * 0.7, 0.1, 3);
}
