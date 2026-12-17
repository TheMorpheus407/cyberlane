// What happens to OPAL and what her Programs do to a target. Program contact: the oval mirror frame, sized by
// the Program's shape. Taking a hit: hairline seams of light open on the struck side and close again (her sheet:
// "fine seam lines along jaw and neck"). Kill: "Flawless.", her emblem as a seal under the fallen. Death: the
// mirror breaks into a few shards and a dim cracked oval stays over her.
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { aimOf, CAMERA_LEAN, GROUND, ICE, LILAC, LINE, mist, ovalFrame, PEARL, POOL } from "./pools.ts";

const WHITE = 0xffffff;

/** Frame height at full size, metres, by Program shape. */
const HIT_SIZE: Record<string, number> = { line: 1.3, cone: 1.05, circle: 1.05, target: 1.2 };

export function programHit(fx: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, shapeKind: string | undefined, ultimate: boolean): void {
  const { ux, uy } = aimOf(dx, dy);
  const size = ultimate ? 0.95 : (HIT_SIZE[shapeKind ?? ""] ?? 0.85);
  ovalFrame(fx, now, 0.38, tx, th, ty, 0, size * 0.4, size, teamHex, { rx: CAMERA_LEAN });
  ovalFrame(fx, now + 0.05, 0.34, tx, th, ty, 0, size * 0.7, size * 1.4, teamHex, { rx: CAMERA_LEAN, p1: 0.7, p2: 1.1, ex0: 0.6 });
  fx.emit(POOL.mirror, now, 0.24, tx, th, ty, teamHex, LILAC, { sx0: size * 0.45, sx1: size * 0.92, rx: CAMERA_LEAN, p2: 1.3, ex0: 0.32, easePower: 3.2 });
  fx.sparks.starFlare(now, tx + (ux >= 0 ? -1 : 1) * size * 0.3, th + size * 0.5, ty, WHITE, ultimate ? 0.32 : 0.45, 0.11, 1.8);
  mist(fx, now, tx, th, ty, ux * 1.8, uy * 1.8, ultimate ? 4 : 7, 0.5, 0.7);
  if (shapeKind === "line") fx.sparks.burst(now, tx, th, ty, PEARL, ICE, fx.scaledCount(8), 8, { x: ux, y: 0.25, z: uy, coneSpread: 0.6 }, 0.9, 1.5);
  fx.lights.burst(now, tx - ux * 0.3, th, ty - uy * 0.3, PEARL, 2.8, ultimate ? 1.1 : 1.6, 0.34, 0.015, 4);
  fx.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: ultimate ? 0.12 : 0.22, tilt: ultimate ? 0.08 : 0.16, life: 0.3, attack: 0.2 });
  fx.triggerHitStop(targetId, now, ultimate ? 0.03 : 0.045);
}

export function takeHit(fx: FxKit, now: number, unitId: number, sx: number, sh: number, sy: number, dx: number, dy: number, attackerHex: number, heavy: boolean): void {
  const { ux, uy } = aimOf(dx, dy);
  // The seams stand on the side the hit came from, beside her body, not across it.
  const bx = sx - ux * 0.42;
  const bz = sy - uy * 0.42;
  const count = heavy ? 3 : 2;
  for (let i = 0; i < count; i++) {
    const off = (i - (count - 1) / 2) * 0.34;
    fx.emit(POOL.seam, now + i * 0.02, heavy ? 0.42 : 0.34, bx + off, sh - 0.45 + i * 0.12, bz + 0.1, attackerHex, LILAC, {
      sx0: 0.06,
      sy0: heavy ? 1.15 : 0.9,
      sz0: 1,
      rx: CAMERA_LEAN,
      rz: off * 0.9,
      p1: -1,
      p2: 1.7,
      p3: LINE.closing,
      ex0: 0.25,
      ex1: 1,
    });
  }
  // She does not flinch far: a mannequin rocks and stands.
  fx.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.1 : 0.05, tilt: heavy ? 0.07 : 0.03, life: 0.26, attack: 0.2 });
  fx.lights.burst(now, bx, sh, bz, PEARL, 1.8, heavy ? 1.0 : 0.6, 0.24, 0.015, 2);
  if (heavy) mist(fx, now, bx, sh, bz, -ux, -uy, 3, 0.3, 0.5);
}

export function kill(fx: FxKit, now: number, vx: number, vy: number, teamHex: number): void {
  fx.emit(POOL.ground, now, 1.5, vx, 0.092, vy, teamHex, LILAC, { sx0: 0.7, sy0: 1, sz0: 0.7, sx1: 1.35, sz1: 1.35, p1: GROUND.seal, p2: 1.8, ex1: 0.3, easePower: 3.4 });
  // The oval stands high above the credit text for a moment, then is gone.
  ovalFrame(fx, now + 0.05, 0.7, vx, 3.0, vy, 0, 0.3, 0.5, teamHex, { rx: CAMERA_LEAN, p1: 0.1, p2: 1.6 });
  fx.sparks.starFlare(now + 0.05, vx - 0.1, 3.2, vy, WHITE, 0.6, 0.16, 2.0);
  mist(fx, now, vx, 0.5, vy, 0, 0, 8, 1.6, 1.1);
  fx.lights.burst(now, vx, 0.8, vy, PEARL, 2.8, 1.4, 0.6, 0.02, 3);
}

export function death(fx: FxKit, now: number, sx: number, sy: number, teamHex: number): void {
  // The cracked mirror stands beyond her lying body, dim, and stays for a while.
  fx.emit(POOL.mirror, now, 1.7, sx, 1.25, sy - 0.6, teamHex, LILAC, { sx0: 1.2, sx1: 1.15, rx: CAMERA_LEAN, p2: 0.8, ex0: 0.06, ex1: 1 });
  ovalFrame(fx, now, 1.7, sx, 1.25, sy - 0.6, 0, 1.25, 1.2, teamHex, { rx: CAMERA_LEAN, p1: -1, p2: 0.7, ex0: 0.2, ex2: 0.2 });
  for (let i = 0; i < 7; i++) {
    const a = (i / 7) * Math.PI * 2 + 0.4;
    const speed = 2.2 + (i % 3) * 0.9;
    fx.sparks.emit(now, SparkKind.Diamond, sx + Math.cos(a) * 0.3, 1.25 + Math.sin(a) * 0.5, sy - 0.55, Math.cos(a) * speed, 1.5 + Math.sin(a) * 1.5, 0.8 + (i % 2) * 0.8, i % 2 === 0 ? PEARL : ICE, 0.2 + (i % 3) * 0.05, 0.8, 1.6, { gravity: 6, drag: 1.2 });
  }
  fx.emit(POOL.ground, now, 2.0, sx, 0.09, sy, teamHex, LILAC, { sx0: 1.3, sy0: 1, sz0: 1.3, p1: GROUND.mist, p2: 0.6, ex1: 0.5 });
  fx.sparks.starFlare(now, sx, 1.4, sy - 0.5, WHITE, 1.0, 0.14, 2.0);
  fx.lights.burst(now, sx, 1.2, sy, PEARL, 3.0, 1.5, 0.5, 0.015, 4);
}
