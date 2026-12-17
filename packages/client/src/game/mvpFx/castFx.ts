// MVP's Programs by delivery shape, each a piece of stage choreography (`docs/characters/mvp.md`):
//   line    a lance lunge: a toothed rack shoots out along the needle, pinions spin on it;
//   cone    a grand port-de-bras: the tutu's feather-plates fan open from the middle to both sides;
//   circle  a stage bow: a clock face lies on the road, its hand runs round, the hour strikes;
//   target  a curtsy that presents the emitter: a thread to the target, a wind-up key that locks over it.
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { cogChips, MVP_TAG } from "./basicAttackFx.ts";
import { FACE_CAMERA, gear, rack, ring, seal } from "./draw.ts";
import { MVP_BRASS, MVP_IVORY } from "./palette.ts";
import { GEAR, RACK, RING, SEAL } from "./shaders.ts";

const TAU = Math.PI * 2;

export function lineAnticipation(fx: FxKit, now: number, c: CastShape): void {
  // The lunge: she is deepest on the release.
  fx.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, slide: 0.34, tilt: 0.2, life: c.windup + 0.3, attack: c.windup / (c.windup + 0.3) });
  rack(fx, now, c.windup + 0.1, c.ox + c.ux * 0.6, 0.1, c.oy + c.uy * 0.6, c.teamHex, { style: RACK.thread, length: Math.max(2, c.length - 0.6), width: 0.07, count: 14, yaw: c.yaw, hdr: 0.9 });
  gear(fx, now, c.windup + 0.06, c.mx, c.mh, c.my, c.teamHex, { style: GEAR.ring, size: 0.36, size1: 0.26, teeth: 12, speed: 30, ratchet: true, tilt: FACE_CAMERA, hdr: 1.3 });
  fx.lights.burst(now, c.mx, c.mh, c.my, MVP_BRASS, 2.0, 1.0, c.windup + 0.1, 0.03, 2);
}

export function lineRelease(fx: FxKit, now: number, c: CastShape): void {
  const length = Math.max(3, c.length);
  const x = c.ox + c.ux * 0.7;
  const z = c.oy + c.uy * 0.7;
  rack(fx, now, 0.46, x, 1.08, z, c.teamHex, { style: RACK.rack, length: length - 0.7, width: Math.max(0.5, c.width * 0.95), count: Math.round(length * 2.4), yaw: c.yaw, hdr: 1.4 });
  for (const [at, size, dir] of [
    [0.3, 0.46, 1],
    [0.62, 0.36, -1],
  ] as const) {
    fx.schedule(now + at * 0.14, (t) =>
      gear(fx, t, 0.34, c.ox + c.ux * length * at, 1.3, c.oy + c.uy * length * at, c.teamHex, { style: GEAR.wheel, size, teeth: 10, speed: 60 * dir, tilt: FACE_CAMERA, hdr: 1.3 }),
    );
  }
  gear(fx, now, 0.26, c.mx, c.mh, c.my, c.teamHex, { style: GEAR.pins, size: 0.3, size1: 1.0, teeth: 14, tilt: FACE_CAMERA, hdr: 1.3, ease: 3.2 });
  fx.sparks.starFlare(now, c.mx, c.mh, c.my, MVP_IVORY, 0.8, 0.12, 2.1);
  cogChips(fx, now, c.mx, c.mh, c.my, c.ux, c.uy, 12, 9, c.teamHex);
  fx.lights.burst(now, c.ox + c.ux * length * 0.35, 1.1, c.oy + c.uy * length * 0.35, MVP_BRASS, 3.2, 1.8, 0.4, 0.015, 4);
  fx.kick(c.unitId, c.ux, c.uy, 3.6, 100);
}

/** Every frame a shot of hers is in flight: the gear itself, flat and spinning, and one tick shed behind it. */
export function shotFlight(fx: FxKit, now: number, id: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number, shed: boolean): void {
  gear(fx, now, 0.07, x, h, y, teamHex, { style: GEAR.wheel, size: 0.42, teeth: 10, speed: 50, tilt: 0.34, yaw: Math.atan2(ux, uy), hdr: 1.35, tag: MVP_TAG + 5000 + (id % 4000) });
  if (shed) {
    rack(fx, now, 0.3, x - ux * 0.55, h, y - uy * 0.55, teamHex, { style: RACK.ticks, length: 0.34, width: 0.15, count: 1, yaw: Math.atan2(ux, uy), hdr: 1.1 });
  }
  fx.lights.hold(now, MVP_TAG + 5000 + (id % 4000), x, h, y, MVP_BRASS, 1.9, 0.8, 0.08, 2);
}

function fanAngles(angleDeg: number): number[] {
  const half = ((angleDeg || 60) * Math.PI) / 360;
  const count = Math.max(5, Math.round(half * 2 * 6.5) | 1);
  return Array.from({ length: count }, (_, i) => (count === 1 ? 0 : -half + (2 * half * i) / (count - 1)));
}

export function coneAnticipation(fx: FxKit, now: number, c: CastShape): void {
  const radius = Math.max(2.5, c.radius);
  ring(fx, now, c.windup + 0.12, c.ox, 0.1, c.oy, c.teamHex, { style: RING.chime, radius, count: 60, share: (c.angleDeg || 60) / 360, wipe: "open", yaw: c.yaw, hdr: 0.95 });
  fx.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, lift: 0.06, tilt: -0.06, life: c.windup + 0.25, attack: c.windup / (c.windup + 0.25) });
}

export function coneRelease(fx: FxKit, now: number, c: CastShape): void {
  const radius = Math.max(2.5, c.radius);
  const angles = fanAngles(c.angleDeg);
  const mid = (angles.length - 1) / 2;
  angles.forEach((a, i) => {
    const order = Math.abs(i - mid);
    // The arms open from the middle: the centre plate is first, the outermost last.
    fx.schedule(now + order * 0.022, (t) =>
      rack(fx, t, 0.44 - order * 0.015, c.ox + c.ux * 0.35, 1.0 - order * 0.03, c.oy + c.uy * 0.35, c.teamHex, {
        style: RACK.plate,
        length: radius * (0.96 - order * 0.025),
        width: radius * 0.13,
        yaw: c.yaw + a,
        navy: i % 2 === 1,
        tilt: -0.05,
        hdr: 1.1,
      }),
    );
  });
  ring(fx, now, 0.44, c.ox, 0.95, c.oy, c.teamHex, { style: RING.plates, radius: radius * 0.9, radius1: radius * 1.04, count: 28, share: (c.angleDeg || 60) / 360, wipe: "open", yaw: c.yaw, hdr: 1.2 });
  for (let i = 0; i < fx.scaledCount(12); i++) {
    const a = c.yaw + angles[i % angles.length] + (Math.random() - 0.5) * 0.1;
    fx.sparks.emit(now, SparkKind.Diamond, c.ox + Math.sin(a) * radius * 0.9, 1.0, c.oy + Math.cos(a) * radius * 0.9, Math.sin(a) * 3.5, 1.0 + Math.random(), Math.cos(a) * 3.5, i % 4 === 0 ? c.teamHex : MVP_BRASS, 0.11, 0.34, 1.6);
  }
  fx.lights.burst(now, c.ox + c.ux * radius * 0.55, 1.0, c.oy + c.uy * radius * 0.55, MVP_BRASS, radius * 0.9, 1.7, 0.4, 0.02, 4);
  fx.kick(c.unitId, c.ux, c.uy, 3.0, 90);
}

export function circleAnticipation(fx: FxKit, now: number, c: CastShape): void {
  const radius = Math.max(1.2, c.radius);
  // The bow: her top tips toward the place, deepest on the release.
  fx.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, tilt: 0.24, lift: -0.02, life: c.windup + 0.34, attack: c.windup / (c.windup + 0.34) });
  seal(fx, now, c.windup + 0.5, c.ax, 0.09, c.ay, c.teamHex, { style: SEAL.dial, size: radius, count: c.windup / (c.windup + 0.5), speed: TAU, phase: c.yaw, ground: true, hdr: 1.1 });
}

export function circleRelease(fx: FxKit, now: number, c: CastShape): void {
  const radius = Math.max(1.2, c.radius);
  ring(fx, now, 0.46, c.ax, 0.11, c.ay, c.teamHex, { style: RING.rim, radius: radius * 0.55, radius1: radius * 1.06, count: 24, spin: 1.6, hdr: 1.05, ease: 3.2 });
  for (const [delay, rise] of [
    [0, 2.4],
    [0.09, 1.7],
  ] as const) {
    fx.schedule(now + delay, (t) => ring(fx, t, 0.5, c.ax, 0.2, c.ay, c.teamHex, { style: RING.chime, radius: radius * 0.8, radius1: radius * 0.95, count: 12, vy: rise, hdr: 1.15 }));
  }
  for (let i = 0; i < 12; i++) {
    const a = (i / 12) * TAU;
    fx.sparks.emit(now, i % 3 === 0 ? SparkKind.Diamond : SparkKind.Streak, c.ax + Math.sin(a) * radius * 0.8, 0.15, c.ay + Math.cos(a) * radius * 0.8, Math.sin(a) * 0.8, 4.5 + Math.random() * 2.5, Math.cos(a) * 0.8, i % 4 === 0 ? c.teamHex : MVP_BRASS, 0.11, 0.42, 1.7);
  }
  fx.sparks.starFlare(now, c.ax, 0.5, c.ay, MVP_IVORY, 1.2, 0.14, 2.2);
  fx.sparks.embers(now, c.ax, c.ay, radius * 0.8, MVP_BRASS, c.teamHex, fx.scaledCount(8), 0.9, 0.2);
  fx.lights.burst(now, c.ax, 0.7, c.ay, MVP_BRASS, radius * 1.9, 2.0, 0.45, 0.015, 4);
  fx.kick(c.unitId, 0, 1, 3.4, 110);
}

export function targetAnticipation(fx: FxKit, now: number, c: CastShape): void {
  const dist = Math.hypot(c.ax - c.mx, c.ay - c.my);
  // The curtsy: a dip, no step.
  fx.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, lift: -0.08, tilt: 0.1, life: c.windup + 0.3, attack: c.windup / (c.windup + 0.3) });
  rack(fx, now, c.windup + 0.2, c.mx, c.mh, c.my, c.teamHex, { style: RACK.thread, length: Math.max(0.5, dist), width: 0.08, count: Math.max(4, Math.round(dist * 2)), yaw: Math.atan2(c.ax - c.mx, c.ay - c.my), hdr: 1.1 });
  ring(fx, now, c.windup + 0.2, c.ax, 0.1, c.ay, c.teamHex, { style: RING.rim, radius: 1.5, radius1: 1.0, count: 16, spin: -3.0, hdr: 1.1 });
  seal(fx, now, c.windup + 0.2, c.ax + c.ux * 1.0, 1.45, c.ay + c.uy * 1.0, c.teamHex, { style: SEAL.key, size: 0.5, speed: 14, tilt: FACE_CAMERA + 0.9, hdr: 1.2 });
}

export function targetRelease(fx: FxKit, now: number, c: CastShape): void {
  seal(fx, now, 0.42, c.ax + c.ux * 1.0, 1.45, c.ay + c.uy * 1.0, c.teamHex, { style: SEAL.key, size: 0.62, size1: 0.5, phase: Math.PI / 4, tilt: FACE_CAMERA + 0.9, hdr: 1.4, ease: 3.0 });
  ring(fx, now, 0.36, c.ax, 0.1, c.ay, c.teamHex, { style: RING.rim, radius: 1.0, radius1: 0.82, count: 16, hdr: 1.5, ease: 4.0 });
  fx.sparks.starFlare(now, c.ax, 1.2, c.ay, MVP_IVORY, 1.0, 0.12, 2.2);
  fx.lights.burst(now, c.ax, 1.2, c.ay, MVP_BRASS, 2.8, 1.8, 0.36, 0.015, 4);
  fx.kick(c.unitId, c.ux, c.uy, 3.2, 100);
}

/**
 * Per-target contact of any Program: a wheel opens on the target and ratchets on. The ultimate strikes everyone
 * around her at once, so there each target gets the wheel alone: no pins, few chips, a small light.
 */
export function programHit(fx: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, ultimate: boolean): void {
  const l = Math.hypot(dx, dy) || 1;
  const ux = dx / l;
  const uy = dy / l;
  const scale = ultimate ? 1.3 : 1.05;
  gear(fx, now, 0.38, tx - ux * 0.25, th, ty - uy * 0.25, teamHex, { style: GEAR.wheel, size: 0.28 * scale, size1: 0.58 * scale, teeth: ultimate ? 16 : 12, speed: 10, ratchet: true, tilt: FACE_CAMERA, hdr: 1.3, ease: 3.4 });
  if (!ultimate) gear(fx, now, 0.32, tx, th, ty, teamHex, { style: GEAR.pins, size: 0.42, size1: 0.95, teeth: 14, tilt: FACE_CAMERA, hdr: 1.05, ease: 3.0 });
  fx.sparks.starFlare(now, tx - ux * 0.25, th, ty - uy * 0.25, MVP_IVORY, ultimate ? 0.7 : 1.2, 0.13, 2.1);
  cogChips(fx, now, tx, th, ty, ux, uy, ultimate ? 5 : 12, 8.5, teamHex);
  fx.lights.burst(now, tx, th, ty, MVP_BRASS, ultimate ? 1.8 : 3.0, ultimate ? 0.9 : 1.8, 0.3, 0.015, ultimate ? 2 : 4);
  fx.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: ultimate ? 0.3 : 0.2, tilt: 0.16, life: 0.3, attack: 0.2 });
  fx.triggerHitStop(targetId, now, ultimate ? 0.055 : 0.044);
}
