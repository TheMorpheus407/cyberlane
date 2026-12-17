// Contact of one of SUDO's Programs on one target: a star on the side the hit comes from, a small hot core,
// shards thrown past the target. The star stays small enough that the struck figure and its bar read through it;
// a line shot (Q) adds the lance that runs on past the target.
import type { FxKit } from "./fxKit.ts";
import { CORE_WHITE, SUDO_APRICOT } from "./fxKit.ts";

interface HitLook {
  /** Star radius at full reach, metres. */
  reach: number;
  life: number;
  shards: number;
  speed: number;
  light: number;
}

const LOOKS: Record<string, HitLook> = {
  ultimate: { reach: 1.25, life: 0.3, shards: 8, speed: 9.0, light: 1.1 },
  line: { reach: 2.1, life: 0.36, shards: 26, speed: 13.5, light: 2.0 },
  cone: { reach: 1.55, life: 0.34, shards: 12, speed: 10.0, light: 1.3 },
  circle: { reach: 1.4, life: 0.32, shards: 12, speed: 9.5, light: 1.3 },
  target: { reach: 1.5, life: 0.32, shards: 14, speed: 10.0, light: 1.4 },
};
const DEFAULT_LOOK: HitLook = { reach: 1.4, life: 0.3, shards: 12, speed: 10.0, light: 1.2 };

export function programHit(
  kit: FxKit,
  now: number,
  targetId: number,
  tx: number,
  th: number,
  ty: number,
  dx: number,
  dy: number,
  teamHex: number,
  shapeKind: string | undefined,
  ultimate: boolean,
): void {
  const look = ultimate ? LOOKS.ultimate : (LOOKS[shapeKind ?? ""] ?? DEFAULT_LOOK);
  const l = Math.hypot(dx, dy) || 1;
  const ux = dx / l;
  const uy = dy / l;
  const yaw = Math.atan2(ux, uy);
  const px = tx - ux * 0.32;
  const pz = ty - uy * 0.32;

  kit.emit("starbursts", now, look.life, px, th, pz, teamHex, SUDO_APRICOT, {
    sx0: look.reach * 0.45,
    sy0: look.reach * 0.38,
    sz0: look.reach * 0.45,
    sx1: look.reach,
    sy1: look.reach * 0.68,
    sz1: look.reach,
    rx: Math.PI * 0.26,
    ry: yaw,
    rz: 0.2,
    vrz: 0.55,
    p2: 1.0,
    easePower: 3.4,
  });
  kit.sparks.starFlare(now, px, th, pz, CORE_WHITE, look.reach * 1.1, 0.14, 2.5);

  if (shapeKind === "line" && !ultimate) {
    kit.emit("lances", now, 0.34, tx + ux * 0.2, th, ty + uy * 0.2, teamHex, SUDO_APRICOT, {
      sx0: 0.7,
      sy0: 0.55,
      sz0: 5.4,
      ry: yaw,
      p1: 1,
      p2: 1.15,
    });
    kit.lights.burst(now, tx + ux * 1.6, 0.5, ty + uy * 1.6, SUDO_APRICOT, 2.4, 1.4, 0.4, 0.015, 3);
  }

  kit.sparks.burst(now, tx, th, ty, teamHex, SUDO_APRICOT, kit.scaledCount(look.shards), look.speed, { x: ux, y: 0.24, z: uy, coneSpread: 0.82 }, 1.3, 1.7);
  kit.lights.burst(now, px, th, pz, ultimate ? SUDO_APRICOT : teamHex, 2.6, look.light, look.life + 0.04, 0.015, 4);
  kit.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: ultimate ? 0.32 : 0.24, tilt: ultimate ? 0.22 : 0.17, life: 0.32, attack: 0.2 });
  kit.triggerHitStop(targetId, now, ultimate ? 0.055 : 0.044);
}
