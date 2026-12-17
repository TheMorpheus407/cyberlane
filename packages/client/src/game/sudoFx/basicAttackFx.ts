// SUDO's basic attack: the tail's crescent behind her, the lance to the target and the star at contact
// (after the key image of the ranged hit and of the melee).
import { pushPeakingIn } from "./bodyMotion.ts";
import type { FxKit } from "./fxKit.ts";
import { CORE_WHITE, SUDO_APRICOT } from "./fxKit.ts";
import { SparkKind } from "./sparks.ts";

interface Aim {
  ux: number;
  uy: number;
  /** Unit vector to the attacker's right. */
  nx: number;
  ny: number;
  yaw: number;
}

function aimOf(dx: number, dy: number): Aim {
  const l = Math.hypot(dx, dy) || 1;
  const ux = dx / l;
  const uy = dy / l;
  return { ux, uy, nx: uy, ny: -ux, yaw: Math.atan2(ux, uy) };
}

/** Square paint chips peeling off the outside of a crescent, as in the key image. */
function crescentChips(kit: FxKit, now: number, cx: number, cz: number, yaw: number, radius: number, count: number, teamHex: number): void {
  for (let i = 0; i < kit.scaledCount(count); i++) {
    const a = yaw + Math.PI + (Math.random() - 0.5) * Math.PI * 1.3;
    const rr = radius * (0.92 + Math.random() * 0.22);
    const speed = 1.6 + Math.random() * 2.6;
    kit.sparks.emit(
      now,
      i % 4 === 0 ? SparkKind.Streak : SparkKind.Diamond,
      cx + Math.sin(a) * rr,
      1.0 + Math.random() * 0.7,
      cz + Math.cos(a) * rr,
      Math.sin(a) * speed,
      0.3 + Math.random() * 1.1,
      Math.cos(a) * speed,
      i % 3 === 0 ? SUDO_APRICOT : teamHex,
      0.10 + Math.random() * 0.10,
      0.36 + Math.random() * 0.22,
      1.5,
    );
  }
}

/** Charge at the tail tip while the tail coils before a shot. */
export function basicPrep(kit: FxKit, now: number, unitId: number, mx: number, mh: number, my: number, teamHex: number, progress: number): void {
  const p = Math.max(0, Math.min(1, progress));
  const size = 0.46 - 0.12 * p;
  kit.emit("spinners", now, 0.09, mx, mh, my, teamHex, SUDO_APRICOT, {
    sx0: size,
    sx1: size * 0.72,
    rx: Math.PI * 0.36,
    p1: now * 3.0,
    p2: 1.2 + 0.4 * p,
    p3: 1,
    tag: 1000 + unitId,
  });
  kit.lights.hold(now, 1000 + unitId, mx, mh, my, teamHex, 2.2, 0.7 * p, 0.08, 1);
}

/** Ranged release: the crescent sweeps behind and over her; step 2 mirrors it, step 3 crosses it with a second stroke. */
export function basicRangedRelease(
  kit: FxKit,
  now: number,
  unitId: number,
  ox: number,
  oy: number,
  mx: number,
  mh: number,
  my: number,
  dx: number,
  dy: number,
  teamHex: number,
  comboStep: number,
): void {
  const { ux, uy, nx, ny, yaw } = aimOf(dx, dy);
  const step = comboStep % 3;
  // The shot kicks her back a little; the finisher more.
  kit.motion.push(unitId, now, { dirX: -ux, dirZ: -uy, slide: step === 2 ? 0.12 : 0.07, tilt: step === 2 ? 0.1 : 0.06, life: 0.22 });
  const finisher = step === 2;
  const flip = step === 1 ? -1 : 1;
  const radius = finisher ? 3.6 : step === 1 ? 3.2 : 3.35;
  const cx = ox - ux * 0.38 + nx * 0.28 * flip;
  const cz = oy - uy * 0.38 + ny * 0.28 * flip;
  const life = finisher ? 0.62 : 0.54;

  kit.emit("slashes", now, life, cx, 1.3, cz, teamHex, SUDO_APRICOT, {
    sx0: -flip * radius * 0.86,
    sy0: 1.18,
    sz0: radius * 0.8,
    sx1: -flip * radius * 1.06,
    sy1: 1.3,
    sz1: radius,
    rx: -0.18 * flip,
    ry: yaw + Math.PI + 0.3 * flip,
    rz: 0.08 * flip,
    vry: -0.9 * flip,
    p1: 4.4,
    p2: 1.18,
    easePower: 3.2,
  });
  for (const [scale, lead, lifeScale] of [
    [1.14, 0.5, 0.8],
    [0.7, -0.35, 0.65],
  ] as const) {
    kit.emit("arcLines", now, life * lifeScale, cx, 1.26, cz, teamHex, SUDO_APRICOT, {
      sx0: -flip * radius * scale * 0.84,
      sy0: 1.0,
      sz0: radius * scale * 0.8,
      sx1: -flip * radius * scale * 1.08,
      sz1: radius * scale * 1.02,
      rx: -0.2 * flip,
      ry: yaw + Math.PI + (0.3 + lead) * flip,
      rz: 0.1 * flip,
      vry: -1.3 * flip,
      p1: 5.0,
      p2: 1.0,
      easePower: 3.0,
    });
  }
  if (finisher) {
    kit.emit("slashes", now, 0.5, ox - ux * 0.22, 1.16, oy - uy * 0.22, SUDO_APRICOT, teamHex, {
      sx0: radius * 0.74,
      sy0: 1.05,
      sz0: radius * 0.74,
      sx1: radius * 0.96,
      sy1: 1.18,
      sz1: radius * 0.96,
      rx: 0.22,
      ry: yaw + Math.PI - 0.2,
      rz: -0.14,
      vry: 0.9,
      p1: 5.0,
      p2: 0.95,
      easePower: 3.0,
    });
  }

  kit.sparks.starFlare(now, mx, mh, my, CORE_WHITE, finisher ? 0.8 : 0.6, 0.12, 2.0);
  crescentChips(kit, now, cx, cz, yaw, radius, finisher ? 20 : 15, teamHex);

  kit.lights.burst(now, cx - ux * radius * 0.6, 1.25, cz - uy * radius * 0.6, teamHex, 2.6, 1.5, life, 0.02, 3);
  kit.lights.burst(now, ox, 0.6, oy, SUDO_APRICOT, 1.8, 0.9, 0.36, 0.02, 2);
}

/** Wind-up of the cleave: she steps in so that she is furthest forward on the hit, `releaseIn` seconds from now. */
export function basicMeleeWindup(kit: FxKit, now: number, unitId: number, dx: number, dy: number, releaseIn: number): void {
  const { ux, uy } = aimOf(dx, dy);
  kit.motion.push(unitId, now, pushPeakingIn(releaseIn, 0.24, { dirX: ux, dirZ: uy, slide: 0.3, tilt: 0.18 }));
}

/** Melee release: one wide cleave that starts behind her and cuts through the target in front. */
export function basicMeleeRelease(kit: FxKit, now: number, unitId: number, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number, stepped: boolean): void {
  const { ux, uy, nx, ny, yaw } = aimOf(dx, dy);
  const second = comboStep % 2 === 1;
  const side = second ? -1 : 1;
  // Without a wind-up seen (another player's SUDO) the step can only follow the cleave, so it stays small.
  if (!stepped) kit.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: 0.12, tilt: 0.1, life: 0.26, attack: 0.2 });
  const radius = second ? 3.4 : 3.25;
  const cx = ox + ux * 0.45 + nx * 0.2 * side;
  const cz = oy + uy * 0.45 + ny * 0.2 * side;
  const ry = yaw + Math.PI * 0.5 * side + (second ? -0.5 : 0.35);

  kit.emit("slashes", now, 0.46, cx, 1.22, cz, teamHex, SUDO_APRICOT, {
    sx0: -side * radius * 0.86,
    sy0: 1.18,
    sz0: radius * 0.8,
    sx1: -side * radius * 1.06,
    sy1: 1.32,
    sz1: radius,
    rx: 0.14 * side,
    ry,
    rz: -0.16 * side,
    vry: -1.5 * side,
    p1: 4.8,
    p2: 1.18,
    easePower: 3.2,
  });
  for (const [scale, lead] of [
    [1.13, 0.4],
    [0.66, -0.3],
  ] as const) {
    kit.emit("arcLines", now, 0.34, cx, 1.2, cz, teamHex, SUDO_APRICOT, {
      sx0: -side * radius * scale * 0.84,
      sy0: 1.0,
      sz0: radius * scale * 0.8,
      sx1: -side * radius * scale * 1.08,
      sz1: radius * scale * 1.02,
      rx: 0.16 * side,
      ry: ry + lead * side,
      rz: -0.18 * side,
      vry: -2.0 * side,
      p1: 5.2,
      p2: 1.0,
      easePower: 3.0,
    });
  }

  crescentChips(kit, now, cx, cz, yaw + Math.PI, radius, 9, teamHex);
  kit.lights.burst(now, ox + ux * 0.6, 1.15, oy + uy * 0.6, teamHex, 2.6, 1.5, 0.42, 0.015, 3);
}

/**
 * Contact, on the server's hit: a small white core on the near side of the target, spikes and shards thrown past
 * it, and for a shot the lance from her hand. Finishers and melee hits get the wider star and a hit-stop.
 */
export function basicHit(
  kit: FxKit,
  now: number,
  targetId: number,
  tx: number,
  th: number,
  ty: number,
  dx: number,
  dy: number,
  teamHex: number,
  comboStep: number,
  melee: boolean,
  sx?: number,
  sy?: number,
): void {
  const heavy = melee || comboStep % 3 === 2;
  const scale = heavy ? 1.2 : 1.0;
  const { ux, uy, yaw } = aimOf(dx, dy);
  const px = tx - ux * 0.32;
  const pz = ty - uy * 0.32;

  if (!melee && sx !== undefined && sy !== undefined) {
    const dist = Math.hypot(px - sx, pz - sy);
    if (dist > 1.4) {
      const lx = (px - sx) / dist;
      const lz = (pz - sy) / dist;
      const length = dist - 0.7;
      kit.emit("lances", now, heavy ? 0.3 : 0.26, sx + lx * 0.7, th + 0.02, sy + lz * 0.7, teamHex, SUDO_APRICOT, {
        sx0: heavy ? 1.4 : 1.2,
        sy0: heavy ? 0.8 : 0.65,
        sz0: length,
        ry: Math.atan2(lx, lz),
        p1: 1,
        p2: 1.15,
      });
    }
  }

  kit.emit("starbursts", now, heavy ? 0.38 : 0.32, px, th, pz, teamHex, SUDO_APRICOT, {
    sx0: 0.7 * scale,
    sy0: 0.6 * scale,
    sz0: 0.7 * scale,
    sx1: (melee ? 1.7 : 2.1) * scale,
    sy1: (melee ? 1.2 : 1.35) * scale,
    sz1: (melee ? 1.7 : 2.1) * scale,
    rx: Math.PI * 0.28,
    ry: yaw,
    rz: 0.22,
    vrz: 0.5,
    p2: 1.0,
    easePower: 3.4,
  });
  if (!melee) {
    kit.emit("spinners", now, heavy ? 0.36 : 0.3, tx + ux * 0.25, th, ty + uy * 0.25, teamHex, SUDO_APRICOT, {
      sx0: 0.5 * scale,
      sx1: 1.15 * scale,
      rx: Math.PI * 0.34,
      ry: dx >= 0 ? -0.18 : 0.18,
      vry: 1.3,
      p1: now * 2.5,
      p2: 1.05,
      easePower: 3.0,
    });
  }
  kit.sparks.starFlare(now, px, th, pz, CORE_WHITE, (melee ? 1.1 : 1.5) * scale, heavy ? 0.14 : 0.12, 2.4);

  kit.sparks.burst(now, tx, th, ty, teamHex, SUDO_APRICOT, kit.scaledCount(heavy ? 26 : 18), heavy ? 10.5 : 9.0, { x: ux, y: 0.26, z: uy, coneSpread: 0.85 }, scale * 1.5, 1.7);
  kit.sparks.embers(now, tx, ty, 1.2, teamHex, SUDO_APRICOT, kit.scaledCount(heavy ? 7 : 4), 0.8, 0.42);

  kit.lights.burst(now, px, th, pz, teamHex, heavy ? 3.2 : 2.8, heavy ? 2.0 : 1.7, 0.36, 0.015, 4);
  kit.lights.burst(now, tx + ux * 0.6, 0.42, ty + uy * 0.6, SUDO_APRICOT, 1.8, 1.1, 0.28, 0.015, 3);

  kit.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.26 : 0.13, tilt: heavy ? 0.2 : 0.1, life: heavy ? 0.3 : 0.22, attack: 0.2 });
  kit.triggerHitStop(targetId, now, heavy ? 0.05 : 0.028);
}
