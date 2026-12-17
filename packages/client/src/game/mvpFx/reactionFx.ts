// What happens to MVP and what she does to others, beyond the hit itself (`docs/characters/mvp.md`):
//   take hit  porcelain cracks and is mended with gold in the same instant, on the side the hit came from;
//   kill      "That feature is now live.": MAINSPRING's key is stamped where the rival fell and turns one notch;
//   death     "This is a known issue.": the mainspring runs down across the road, her cogs roll away from her.
import type { FxKit } from "../sudoFx/fxKit.ts";
import { cogChips } from "./basicAttackFx.ts";
import { FACE_CAMERA, gear, ring, seal } from "./draw.ts";
import { MVP_BRASS, MVP_IVORY, MVP_KINTSUGI } from "./palette.ts";
import { GEAR, RING, SEAL } from "./shaders.ts";

const TAU = Math.PI * 2;

export function takeHit(fx: FxKit, now: number, unitId: number, sx: number, sh: number, sy: number, dx: number, dy: number, attackerHex: number, heavy: boolean): void {
  const l = Math.hypot(dx, dy) || 1;
  const ux = dx / l;
  const uy = dy / l;
  // The plate stands beside her, toward the attacker, so her body and bar stay clear.
  const px = sx - ux * 0.55;
  const pz = sy - uy * 0.55;
  seal(fx, now, heavy ? 0.42 : 0.32, px, sh + 0.1, pz, attackerHex, { style: SEAL.cracks, size: heavy ? 0.62 : 0.46, phase: (unitId * 1.7 + now * 3) % 9, tilt: FACE_CAMERA + 0.9, hdr: heavy ? 1.6 : 1.35 });
  cogChips(fx, now, px, sh, pz, ux, uy, heavy ? 7 : 4, 4.5, MVP_KINTSUGI);
  if (heavy) fx.lights.burst(now, px, sh, pz, MVP_KINTSUGI, 2.0, 1.1, 0.26, 0.015, 2);
}

export function kill(fx: FxKit, now: number, vx: number, vy: number, teamHex: number): void {
  seal(fx, now, 1.5, vx, 0.095, vy, teamHex, { style: SEAL.key, size: 1.0, size1: 1.1, speed: 3, ground: true, hdr: 1.2, ease: 3.0 });
  ring(fx, now, 1.3, vx, 0.09, vy, teamHex, { style: RING.rim, radius: 1.45, radius1: 1.6, count: 24, spin: 0.7, hdr: 1.0 });
  ring(fx, now, 0.5, vx, 0.3, vy, teamHex, { style: RING.chime, radius: 1.2, radius1: 1.6, count: 12, vy: 2.2, hdr: 1.2 });
  fx.sparks.starFlare(now, vx, 1.0, vy, MVP_IVORY, 1.3, 0.15, 2.2);
  fx.sparks.embers(now, vx, vy, 1.5, MVP_BRASS, teamHex, fx.scaledCount(10), 1.2, 0.2);
  fx.lights.burst(now, vx, 0.8, vy, MVP_BRASS, 3.4, 1.8, 0.7, 0.03, 4);
}

export function death(fx: FxKit, now: number, sx: number, sy: number, teamHex: number): void {
  // The spring starts outside her lying body and runs down slowly; it is dim, a loss and not a strike.
  seal(fx, now, 2.0, sx, 0.09, sy, teamHex, { style: SEAL.spring, size: 1.2, size1: 2.3, count: 3, speed: 1.4, ground: true, hdr: 0.8, ease: 1.6 });
  seal(fx, now, 1.4, sx, 0.095, sy, teamHex, { style: SEAL.cracks, size: 2.0, phase: (now * 5) % 7, ground: true, hdr: 1.2 });
  for (let i = 0; i < 5; i++) {
    const a = (i / 5) * TAU + 0.4;
    const speed = 1.3 + (i % 3) * 0.45;
    gear(fx, now, 1.1 + (i % 2) * 0.3, sx + Math.sin(a) * 0.5, 0.2, sy + Math.cos(a) * 0.5, teamHex, {
      style: i % 2 === 0 ? GEAR.wheel : GEAR.ring,
      size: 0.2 + (i % 3) * 0.06,
      teeth: 8 + (i % 3) * 2,
      speed: 14 - i * 2,
      tilt: FACE_CAMERA,
      vx: Math.sin(a) * speed,
      vz: Math.cos(a) * speed,
      hdr: 0.95,
      ease: 1.4,
    });
  }
  cogChips(fx, now, sx, 1.0, sy, 0, 1, 12, 3.2, teamHex);
  fx.sparks.embers(now, sx, sy, 1.4, MVP_BRASS, teamHex, fx.scaledCount(9), 1.5, 0.2);
  fx.lights.burst(now, sx, 0.8, sy, MVP_KINTSUGI, 3.0, 1.2, 0.8, 0.04, 3);
}
