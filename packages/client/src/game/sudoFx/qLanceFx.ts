// SUDO's Q (`needle`): thin trails gather at her tail during the wind-up, the shot leaves through two gate hoops,
// and the lance grows from the muzzle to wherever the shot is, so it reaches the target when the server's shot
// does. The contact itself is `programHitFx.ts`.
import type { CastShape } from "./castShape.ts";
import type { FxKit } from "./fxKit.ts";
import { CORE_WHITE, SUDO_APRICOT } from "./fxKit.ts";
import { SparkKind } from "./sparks.ts";
import { STROKE } from "./strokeShader.ts";

/** Half the angle a wisp spans; has to match the wisp geometry of the manager. */
export const WISP_HALF_SPAN = Math.PI * 0.31;

/** One gathering trail: an arc that ends at her, curling back on one side. */
function wisp(kit: FxKit, now: number, life: number, c: CastShape, side: 1 | -1, radius: number, lift: number, tilt: number, hex: number): void {
  const nx = c.uy * side;
  const ny = -c.ux * side;
  const toHer = Math.atan2(-nx, -ny);
  kit.emit("wisps", now, life, c.ox + nx * radius - c.ux * 0.15, lift, c.oy + ny * radius - c.uy * 0.15, hex, SUDO_APRICOT, {
    sx0: side * radius,
    sy0: 1,
    sz0: radius,
    sx1: side * radius * 1.08,
    sz1: radius * 1.08,
    rx: tilt,
    ry: toHer - side * WISP_HALF_SPAN,
    p1: 5,
    p2: 1.1,
    p3: STROKE.slash,
    easePower: 2.4,
  });
}

/** Key press to release: the charge at the tail tip closes while the trails sweep in from behind. */
export function qAnticipation(kit: FxKit, now: number, c: CastShape): void {
  const life = c.windup + 0.16;
  // She draws back into the shot, then the release throws her back.
  kit.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.06, tilt: 0.1, life: c.windup + 0.08, attack: 0.85 });
  kit.emit("spinners", now, c.windup + 0.05, c.mx, c.mh, c.my, c.teamHex, SUDO_APRICOT, {
    sx0: 0.7,
    sx1: 0.3,
    rx: Math.PI * 0.5,
    ry: c.yaw,
    vrz: 9,
    p1: now * 3,
    p2: 1.3,
    ex0: 0.4,
  });
  wisp(kit, now, life, c, 1, 2.3, 1.25, 0.2, c.teamHex);
  wisp(kit, now, life, c, -1, 2.1, 0.8, -0.16, c.teamHex);
  wisp(kit, now + 0.03, life, c, 1, 1.5, 1.0, 0.34, SUDO_APRICOT);
  wisp(kit, now + 0.05, life, c, -1, 1.35, 1.1, -0.3, c.teamHex);
  wisp(kit, now + 0.07, life, c, 1, 3.0, 1.5, 0.1, c.teamHex);
  kit.lights.burst(now, c.mx, c.mh, c.my, c.teamHex, 2.4, 1.1, c.windup + 0.1, c.windup * 0.8, 2);
}

/** The release: a flash at the muzzle and two hoops the shot passes through. */
export function qRelease(kit: FxKit, now: number, c: CastShape): void {
  kit.sparks.starFlare(now, c.mx, c.mh, c.my, CORE_WHITE, 1.2, 0.12, 2.4);
  kit.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.2, tilt: 0.13, life: 0.34, attack: 0.18 });
  kit.kick(c.unitId, -c.ux, -c.uy, 5, 110);
  for (const [along, size, delay] of [
    [0.9, 0.85, 0],
    [1.9, 0.62, 0.04],
  ] as const) {
    kit.emit("spinners", now + delay, 0.36, c.ox + c.ux * along, 1.12, c.oy + c.uy * along, c.teamHex, SUDO_APRICOT, {
      sx0: size * 0.5,
      sx1: size * 1.25,
      rx: Math.PI * 0.5,
      ry: c.yaw,
      vrz: 7,
      p1: now * 3,
      p2: 1.3,
      easePower: 3,
    });
  }
  kit.lights.burst(now, c.ox + c.ux * 1.2, 1.1, c.oy + c.uy * 1.2, c.teamHex, 2.6, 1.6, 0.3, 0.015, 3);
}

/** A shot in flight, called every frame it is visible: `sx`/`sy` is where this shot was first seen. */
export function qFlight(kit: FxKit, now: number, id: number, sx: number, sy: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number, shed: boolean): void {
  const length = Math.max(0.4, Math.hypot(x - sx, y - sy) + 0.35);
  const yaw = Math.atan2(ux, uy);
  kit.emit("lances", now, 0.1, x + ux * 0.35 - ux * length, h, y + uy * 0.35 - uy * length, teamHex, SUDO_APRICOT, {
    sx0: 1.0,
    sy0: 0.8,
    sz0: length,
    ry: yaw,
    p1: 0,
    p2: 1.15,
    tag: 2000 + id,
  });
  const coil = Math.min(length, 3.4);
  kit.emit("helices", now, 0.1, x - ux * coil, h, y - uy * coil, teamHex, SUDO_APRICOT, {
    sx0: 0.95,
    sy0: 0.95,
    sz0: coil,
    ry: yaw,
    rz: now * 9,
    p1: 6.2,
    p2: 1.1,
    p3: STROKE.ribbon,
    tag: 2200 + id,
  });
  kit.lights.hold(now, 2000 + id, x, h, y, teamHex, 2.4, 1.5, 0.09, 2);
  if (!shed) return;
  kit.sparks.emit(
    now,
    SparkKind.Streak,
    x - ux * 0.5 + (Math.random() - 0.5) * 0.3,
    h + (Math.random() - 0.5) * 0.3,
    y - uy * 0.5 + (Math.random() - 0.5) * 0.3,
    -ux * 3 + (Math.random() - 0.5) * 2,
    0.4 + Math.random() * 0.8,
    -uy * 3 + (Math.random() - 0.5) * 2,
    Math.random() < 0.4 ? SUDO_APRICOT : teamHex,
    0.08,
    0.26,
    1.6,
  );
}
