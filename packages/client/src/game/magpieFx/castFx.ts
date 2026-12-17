// MAGPIE's Programs by shape (`docs/characters/magpie.md`): for a line she squats and braces DOLORES with both
// hands, and the road tears open along the line; for a cone she slings the arm across her front like a shovel,
// and the gouges follow it; for a ground area she hoists DOLORES and slams it into the pavement; for a single
// target she flicks, and a trap of saw teeth snaps shut on it. Team-coloured saw edges mark each exact area.
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { GROUND, POOL, RUST, SCRAP, SPARK_YELLOW } from "./palette.ts";
import { chips, gearFlash, mark, ROAD, seed, swing, weldGlare, weldSparks } from "./scrap.ts";

/** A scrap plate driven up out of the road at (`x`, `z`), leaning `lean` radians toward heading `yaw`. */
export function plate(fx: FxKit, now: number, life: number, x: number, z: number, teamHex: number, yaw: number, height: number, width: number, lean: number): void {
  fx.emit(POOL.shard, now, life, x, 0.02, z, teamHex, RUST, {
    sx0: width,
    sy0: width,
    sz0: height * 0.25,
    sz1: height,
    rx: -Math.PI / 2 + lean,
    ry: yaw,
    p1: seed(),
    p2: 1.3,
    p3: SCRAP.plate,
    easePower: 5,
  });
}

/** Line, key press: she braces. A gear turns on the road under her and the arc at her knuckles spits. */
export function lineAnticipation(fx: FxKit, now: number, c: CastShape): void {
  gearFlash(fx, now, c.windup + 0.1, c.ox, ROAD + 0.02, c.oy, c.teamHex, 1.25, 0.9, c.yaw, 0, -7);
  weldGlare(fx, now, c.mx, c.mh, c.my, 0.5, c.windup);
  weldSparks(fx, now, c.mx, c.mh, c.my, -c.ux * 0.3, 0.2, -c.uy * 0.3, 5, 3, 0.8);
  // The squat: the body sinks back before it drives forward.
  fx.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, slide: 0.1, tilt: -0.08, life: c.windup + 0.05, attack: 0.7 });
}

/** Line, release: the fissure runs out along the exact line and plates stand up along it, one after another. */
export function lineRelease(fx: FxKit, now: number, c: CastShape): void {
  const length = Math.max(2, c.length);
  const half = Math.max(0.35, c.width * 0.5);
  fx.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, slide: 0.16, tilt: 0.14, life: 0.3, attack: 0.2 });
  fx.kick(c.unitId, c.ux, c.uy, 4.5, 110);
  mark(fx, now, 1.2, c.ox + c.ux * length * 0.5, c.oy + c.uy * length * 0.5, c.teamHex, GROUND.fissure, half, length * 0.5, c.yaw);
  const count = Math.max(4, Math.round(length / 1.3));
  for (let i = 0; i < count; i++) {
    const t = (i + 0.6) / count;
    const side = i % 2 === 0 ? 1 : -1;
    const x = c.ox + c.ux * length * t + c.uy * half * 0.75 * side;
    const z = c.oy + c.uy * length * t - c.ux * half * 0.75 * side;
    plate(fx, now + t * 0.2, 0.55, x, z, c.teamHex, c.yaw + side * 0.5, 0.9 + 0.7 * Math.random(), 0.5, 0.22 * side);
  }
  gearFlash(fx, now, 0.26, c.mx, c.mh, c.my, c.teamHex, 0.3, 0.9, c.yaw, Math.PI / 2);
  weldGlare(fx, now, c.mx, c.mh, c.my, 0.9);
  weldSparks(fx, now, c.mx, c.mh, c.my, c.ux, 0.3, c.uy, 16, 11, 0.45);
  chips(fx, now + 0.06, c.ox + c.ux * length * 0.4, 0.3, c.oy + c.uy * length * 0.4, c.ux * 0.4, 1, c.uy * 0.4, 8, 5, c.teamHex);
}

/** A Program shot of hers in flight: a saw blade standing in its line of flight, sparks falling from it. */
export function shotFlight(fx: FxKit, now: number, id: number, _sx: number, _sy: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number, shed: boolean): void {
  fx.emit(POOL.gear, now, 0.09, x, h, y, teamHex, RUST, {
    sx0: 0.62,
    sy0: 0.62,
    sz0: 0.62,
    ry: Math.atan2(ux, uy),
    // The blade stands in the plane of its flight and rolls forward in it.
    rz: Math.PI / 2,
    rx: -now * 22,
    p1: 3,
    p2: 1.4,
    p3: SCRAP.ring,
    tag: 3000 + id,
  });
  fx.lights.hold(now, 3000 + id, x, h, y, RUST, 2.4, 1.1, 0.09, 2);
  if (shed) weldSparks(fx, now, x, h - 0.2, y, -ux * 0.6, -0.1, -uy * 0.6, 2, 3.5, 0.5);
}

/** Cone, key press: DOLORES is drawn back on her right; a warning of teeth stands on the cone's far edge. */
export function coneAnticipation(fx: FxKit, now: number, c: CastShape): void {
  weldGlare(fx, now, c.mx, c.mh, c.my, 0.45, c.windup);
  fx.motion.push(c.unitId, now, { dirX: c.uy, dirZ: -c.ux, slide: 0.08, tilt: 0.1, life: c.windup + 0.05, attack: 0.7 });
}

/** Cone, release: one wide flat saw arc from her right to her left across the cone, gouges following it. */
export function coneRelease(fx: FxKit, now: number, c: CastShape): void {
  const R = Math.max(1.5, c.radius);
  const halfA = (Math.max(20, c.angleDeg) * Math.PI) / 360;
  fx.motion.push(c.unitId, now, { dirX: c.ux - c.uy * 0.5, dirZ: c.uy + c.ux * 0.5, slide: 0.18, tilt: 0.16, life: 0.34, attack: 0.25 });
  fx.kick(c.unitId, -c.uy, c.ux, 4.5, 120);
  mark(fx, now, 1.1, c.ox, c.oy, c.teamHex, GROUND.gouge, R, R, c.yaw, halfA);
  // The arc is DOLORES's own reach; the gouges on the road carry the sweep out to the cone's edge.
  swing(fx, now, 0.42, c.ox, 0.8, c.oy, c.teamHex, { yaw: c.yaw, pitch: 0, roll: 0.14, dir: -1, radius: 1.7, carry: 0.5, hdr: 1.45 });
  // Scrap flung off the shovel along the arc, from her right to her left.
  const throws = 6;
  for (let i = 0; i < throws; i++) {
    const a = c.yaw + halfA - (2 * halfA * (i + 0.5)) / throws;
    const dx = Math.sin(a);
    const dz = Math.cos(a);
    chips(fx, now + i * 0.018, c.ox + dx * R * 0.55, 0.5, c.oy + dz * R * 0.55, dx, 0.5, dz, 3, 7, c.teamHex, 0.4);
    weldSparks(fx, now + i * 0.018, c.ox + dx * R * 0.8, 0.15, c.oy + dz * R * 0.8, dx, 0.7, dz, 3, 5, 0.5);
  }
  fx.lights.burst(now, c.ox + c.ux * R * 0.5, 0.8, c.oy + c.uy * R * 0.5, RUST, R * 0.9, 1.6, 0.4, 0.015, 4);
}

/** Ground area, key press: DOLORES goes up; on the aim point a ring of teeth closes onto the exact radius. */
export function slamAnticipation(fx: FxKit, now: number, c: CastShape): void {
  const R = Math.max(0.8, c.radius);
  mark(fx, now, c.windup + 0.08, c.ax, c.ay, c.teamHex, GROUND.warn, R * 1.22, R * 1.22);
  weldGlare(fx, now, c.mx, c.mh + 0.5, c.my, 0.6, c.windup);
  fx.motion.push(c.unitId, now, { dirX: -c.ux, dirZ: -c.uy, lift: 0.12, tilt: 0.08, life: c.windup + 0.04, attack: 0.8 });
}

/** Ground area, release: the crater on the exact radius, plates thrown up along its rim, the taller ones behind. */
export function slamRelease(fx: FxKit, now: number, c: CastShape): void {
  const R = Math.max(0.8, c.radius);
  fx.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, slide: 0.2, tilt: 0.24, life: 0.36, attack: 0.15 });
  fx.kick(c.unitId, 0, 1, 7, 140);
  mark(fx, now, 1.5, c.ax, c.ay, c.teamHex, GROUND.crater, R, R, Math.random() * Math.PI * 2);
  gearFlash(fx, now, 0.34, c.ax, ROAD + 0.03, c.ay, c.teamHex, R * 0.3, R * 1.12, 0, 0, 2.5);
  const plates = 9;
  for (let i = 0; i < plates; i++) {
    const a = (i / plates) * Math.PI * 2 + 0.3;
    // World +z is toward the camera: plates at the back stand tall, those in front stay low and cover nobody.
    const back = 0.5 - 0.5 * Math.cos(a);
    const height = (0.5 + 1.5 * back) * (0.8 + Math.random() * 0.4);
    plate(fx, now + i * 0.006, 0.6, c.ax + Math.sin(a) * R * 0.98, c.ay + Math.cos(a) * R * 0.98, c.teamHex, a, height, 0.55, 0.35);
  }
  weldGlare(fx, now, c.ax, 0.4, c.ay, 1.2, 0.14);
  weldSparks(fx, now, c.ax, 0.2, c.ay, 0, 1.6, 0, 20, 8.5, 1.2);
  chips(fx, now, c.ax, 0.3, c.ay, 0, 1.4, 0, 10, 6.5, c.teamHex, 1.3);
  fx.sparks.embers(now + 0.15, c.ax, c.ay, R * 0.9, RUST, SPARK_YELLOW, fx.scaledCount(8), 1.0, 0.2);
  fx.lights.burst(now, c.ax, 1.0, c.ay, RUST, R * 1.3 + 1.5, 2.2, 0.5, 0.012, 5);
  fx.lights.burst(now, c.ax, 0.6, c.ay, c.teamHex, R + 1, 1.2, 0.7, 0.03, 3);
}

function jaw(fx: FxKit, now: number, life: number, x: number, z: number, teamHex: number, yaw: number, r0: number, r1: number, ease: number): void {
  fx.emit(POOL.jaw, now, life, x, ROAD + 0.04, z, teamHex, RUST, {
    sx0: r0,
    sy0: 1,
    sz0: r0,
    sx1: r1,
    sz1: r1,
    ry: yaw,
    p1: seed(),
    p2: 1.4,
    p3: SCRAP.ring,
    easePower: ease,
  });
}

/** Single target, key press: the trap lies open around the aim point, one jaw before it and one behind. */
export function trapAnticipation(fx: FxKit, now: number, c: CastShape): void {
  for (const turn of [0, Math.PI]) jaw(fx, now, c.windup + 0.03, c.ax, c.ay, c.teamHex, c.yaw + Math.PI / 2 + turn, 1.75, 1.5, 1.5);
  weldGlare(fx, now, c.mx, c.mh, c.my, 0.4, c.windup);
}

/** Single target, release: the jaws snap shut, the teeth meet, chips and sparks jump. */
export function trapRelease(fx: FxKit, now: number, c: CastShape): void {
  fx.motion.push(c.unitId, now, { dirX: c.uy, dirZ: -c.ux, slide: 0.06, tilt: 0.14, life: 0.3, attack: 0.2 });
  for (const turn of [0, Math.PI]) jaw(fx, now, 0.5, c.ax, c.ay, c.teamHex, c.yaw + Math.PI / 2 + turn, 1.5, 0.82, 9);
  gearFlash(fx, now + 0.05, 0.26, c.ax, 1.1, c.ay, c.teamHex, 0.3, 0.95, c.yaw, Math.PI * 0.36);
  weldGlare(fx, now + 0.05, c.ax, 0.9, c.ay, 0.9, 0.12);
  weldSparks(fx, now + 0.05, c.ax, 0.3, c.ay, 0, 1.4, 0, 12, 7, 1.1);
  chips(fx, now + 0.05, c.ax, 0.4, c.ay, 0, 1.2, 0, 6, 5, c.teamHex, 1.2);
  fx.lights.burst(now + 0.05, c.ax, 0.8, c.ay, c.teamHex, 2.8, 1.7, 0.36, 0.012, 4);
}
