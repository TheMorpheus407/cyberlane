// MVP's self-cast and ultimate, and her dash (`docs/characters/mvp.md`).
//   self / ultimate  a high fifth position with a full double turn of the key: the mainspring under her winds
//                    tight, the key over her head ratchets, and on the release the spring lets go across the area;
//   dash             a grand jete: plates mark the arc of the leap in the air, the landing strikes a chime.
import type * as THREE from "three";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { MVP_TAG } from "./basicAttackFx.ts";
import { FACE_CAMERA, rack, ring, seal } from "./draw.ts";
import { MVP_BRASS, MVP_IVORY } from "./palette.ts";
import { RACK, RING, SEAL } from "./shaders.ts";

const TAU = Math.PI * 2;
/** The key stands beside her at shoulder height while she casts on herself, clear of her bar. */
const KEY_HEIGHT = 1.7;
const KEY_SIDE = -1.05;

export function selfAnticipation(fx: FxKit, now: number, unitId: number, ox: number, oy: number, teamHex: number, windup: number, ultimate: boolean): void {
  const hold = windup + 0.1;
  // She rises onto full pointe and hangs there through the release.
  fx.motion.push(unitId, now, { dirX: 0, dirZ: 1, lift: ultimate ? 0.2 : 0.12, life: windup + (ultimate ? 0.75 : 0.45), attack: windup / (windup + 0.6) });
  seal(fx, now, hold, ox, 0.09, oy, teamHex, { style: SEAL.spring, size: ultimate ? 2.2 : 1.6, size1: ultimate ? 1.0 : 0.8, count: 5, speed: -14, ground: true, hdr: 1.2, ease: 2.0 });
  seal(fx, now, hold, ox + KEY_SIDE, KEY_HEIGHT, oy, teamHex, { style: SEAL.key, size: ultimate ? 0.6 : 0.45, speed: 22, tilt: FACE_CAMERA + 0.9, hdr: 1.25 });
  fx.lights.burst(now, ox, 1.2, oy, teamHex, 2.6, 1.3, hold, 0.05, 3);
}

export function selfRelease(fx: FxKit, now: number, unitId: number, ox: number, oy: number, radius: number, teamHex: number, ultimate: boolean): void {
  const R = Math.max(2.6, radius || 3);
  const hold = ultimate ? 0.95 : 0.6;

  seal(fx, now, hold, ox, 0.09, oy, teamHex, { style: SEAL.spring, size: 1.0, size1: R * 1.02, count: ultimate ? 5 : 4, speed: 9, ground: true, hdr: 1.0, ease: 3.4 });
  ring(fx, now, hold * 0.8, ox, 0.12, oy, teamHex, { style: RING.rim, radius: R * 0.4, radius1: R * 1.04, count: 30, spin: 2.4, hdr: 1.1, ease: 3.4 });
  // The pirouette's plates at hip height, well inside the area so the fight in it stays open.
  ring(fx, now, 0.4, ox, 1.0, oy, teamHex, { style: RING.plates, radius: 1.0, radius1: 1.7, count: 16, spin: 8, hdr: 1.05, ease: 3.0 });
  seal(fx, now, hold, ox + KEY_SIDE, KEY_HEIGHT, oy, teamHex, { style: SEAL.key, size: ultimate ? 0.66 : 0.5, size1: ultimate ? 0.8 : 0.58, speed: 30, tilt: FACE_CAMERA + 0.9, hdr: 1.35, ease: 3.0 });

  const chimes = ultimate ? 3 : 1;
  for (let i = 0; i < chimes; i++) {
    fx.schedule(now + i * 0.1, (t) => ring(fx, t, 0.55, ox, 0.25, oy, teamHex, { style: RING.chime, radius: R * (0.5 + i * 0.16), radius1: R * (0.62 + i * 0.16), count: 12, vy: 2.6 - i * 0.5, hdr: 1.15 }));
  }
  if (ultimate) {
    fx.schedule(now + 0.16, (t) => ring(fx, t, 0.6, ox, 0.12, oy, teamHex, { style: RING.rim, radius: R * 0.5, radius1: R * 1.08, count: 42, spin: -1.8, hdr: 1.0, ease: 3.0 }));
  }

  // The music box plays: twelve pins leap from the rim, as on a dial.
  const pins = fx.scaledCount(12);
  for (let i = 0; i < pins; i++) {
    const a = (i / pins) * TAU;
    fx.sparks.emit(now, i % 2 === 0 ? SparkKind.Diamond : SparkKind.Streak, ox + Math.sin(a) * R * 0.92, 0.15, oy + Math.cos(a) * R * 0.92, Math.sin(a) * 1.2, 4 + Math.random() * 3, Math.cos(a) * 1.2, i % 4 === 0 ? teamHex : i % 3 === 0 ? MVP_IVORY : MVP_BRASS, 0.12, 0.5, 1.8);
  }
  fx.sparks.starFlare(now, ox + KEY_SIDE, KEY_HEIGHT, oy, MVP_IVORY, ultimate ? 1.2 : 0.8, 0.16, 2.2);
  fx.sparks.embers(now, ox, oy, R * 0.9, MVP_BRASS, teamHex, fx.scaledCount(8), 1.1, 0.2);
  fx.lights.burst(now, ox, 1.2, oy, MVP_BRASS, R * 1.3, ultimate ? 1.5 : 1.2, hold * 0.7, 0.02, 5);
  fx.lights.burst(now, ox, 0.3, oy, teamHex, R * 1.1, 0.9, hold * 0.6, 0.02, 4);
  fx.kick(unitId, 0, 1, ultimate ? 5.5 : 3.6, ultimate ? 150 : 110);
}

/** Height of the leap's arc at share `t` of its length. */
function leapHeight(t: number): number {
  return 0.25 + 4 * 0.95 * t * (1 - t);
}

export function dashLaunch(fx: FxKit, now: number, unitId: number, ox: number, oy: number, ux: number, uy: number, yaw: number, length: number, windup: number, teamHex: number, sourceRoot: THREE.Object3D | null | undefined): void {
  // The leap itself: up and forward over the dash, down on the landing.
  fx.motion.push(unitId, now + windup, { dirX: ux, dirZ: uy, lift: 0.42, tilt: 0.16, life: 0.34, attack: 0.4 });
  fx.kick(unitId, ux, uy, 3.2, 100);
  fx.ghosts.capture(now, sourceRoot, teamHex, MVP_BRASS, windup + 0.36, 1.3);

  ring(fx, now, windup + 0.3, ox, 0.1, oy, teamHex, { style: RING.chime, radius: 0.8, radius1: 1.3, count: 12, hdr: 1.1 });
  const steps = 5;
  for (let i = 0; i < steps; i++) {
    const t = (i + 0.5) / steps;
    fx.schedule(now + windup + t * 0.1, (at) =>
      rack(fx, at, 0.4 - t * 0.1, ox + ux * length * (t - 0.11), leapHeight(t), oy + uy * length * (t - 0.11), teamHex, {
        style: RACK.plate,
        length: length * 0.22,
        width: 0.5,
        yaw,
        tilt: -(1 - 2 * t) * 0.7,
        navy: i % 2 === 1,
        hdr: 1.25,
      }),
    );
  }
  rack(fx, now + windup, 0.5, ox, 0.09, oy, teamHex, { style: RACK.ticks, length, width: 0.16, count: Math.round(length * 2.4), yaw, hdr: 1.0 });
  fx.lights.burst(now, ox, 1.0, oy, MVP_BRASS, 2.2, 1.3, windup + 0.3, 0.02, 3);
}

/** On the release: the landing rings, where the leap comes down. */
export function dashLanding(fx: FxKit, now: number, ox: number, oy: number, ux: number, uy: number, length: number, teamHex: number): void {
  fx.schedule(now + 0.12, (t) => {
    const lx = ox + ux * length;
    const lz = oy + uy * length;
    ring(fx, t, 0.42, lx, 0.1, lz, teamHex, { style: RING.rim, radius: 0.5, radius1: 1.2, count: 16, spin: 2.6, hdr: 1.0, ease: 3.2 });
    fx.sparks.embers(t, lx, lz, 0.8, MVP_BRASS, teamHex, fx.scaledCount(5), 0.7, 0.15);
    fx.lights.burst(t, lx, 0.6, lz, MVP_BRASS, 2.4, 1.5, 0.34, 0.015, 3);
  });
}

/** Every frame of the leap: brass chips shed from the tutu and a light that travels with her. */
export function dashFrame(fx: FxKit, now: number, unitId: number, x: number, y: number, ux: number, uy: number, teamHex: number, emit: boolean): void {
  fx.lights.hold(now, MVP_TAG + 9000 + unitId, x, 1.0, y, MVP_BRASS, 2.2, 1.0, 0.1, 2);
  if (!emit) return;
  fx.sparks.emit(now, SparkKind.Diamond, x - ux * 0.3, 0.9 + Math.random() * 0.5, y - uy * 0.3, -ux * 2 + (Math.random() - 0.5) * 2, 0.6, -uy * 2 + (Math.random() - 0.5) * 2, Math.random() < 0.3 ? teamHex : MVP_BRASS, 0.1, 0.32, 1.5);
}
