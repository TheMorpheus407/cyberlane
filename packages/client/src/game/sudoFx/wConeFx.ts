// SUDO's W (`sweep`): two blades swing across the cone from her hand to its arc, one in the team colour and one
// warm, over a thin etched sector that marks the exact area.
// Each struck target gets its own small contact from `programHitFx.ts`; the sector's floor stays dark.
import type { CastShape } from "./castShape.ts";
import type { FxKit } from "./fxKit.ts";
import { CORE_WHITE, SUDO_APRICOT } from "./fxKit.ts";
import { SparkKind } from "./sparks.ts";
import { STROKE } from "./strokeShader.ts";

/** The blade geometry is drawn for a cone of this half angle. */
const BLADE_HALF_ANGLE = Math.PI / 6;

function halfAngleOf(c: CastShape): number {
  return Math.max(0.2, ((c.angleDeg || 60) * Math.PI) / 360);
}

/** Key press to release: the tail tip lights up; the build's telegraph shows the area. */
export function wAnticipation(kit: FxKit, now: number, c: CastShape): void {
  kit.sparks.starFlare(now, c.mx, c.mh, c.my, CORE_WHITE, 0.8, c.windup + 0.05, 2.2);
  kit.lights.burst(now, c.ox + c.ux * 1.2, 1.0, c.oy + c.uy * 1.2, c.teamHex, 2.4, 0.9, c.windup + 0.1, c.windup * 0.8, 2);
}

export function wRelease(kit: FxKit, now: number, c: CastShape): void {
  const reach = Math.max(2.5, c.radius || c.length || 5);
  const half = halfAngleOf(c);
  // She throws herself into the sweep.
  kit.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, slide: 0.24, tilt: 0.18, life: 0.38, attack: 0.25 });
  kit.kick(c.unitId, c.ux, c.uy, 5, 110);
  const spread = Math.tan(half) / Math.tan(BLADE_HALF_ANGLE);

  kit.emit("seals", now, 0.62, c.ox, 0.09, c.oy, c.teamHex, SUDO_APRICOT, {
    sx0: reach,
    sy0: 1,
    sz0: reach,
    ry: c.yaw,
    p1: 2,
    p2: 0.95,
    p3: 1,
    ex0: half,
  });

  for (const [side, hex, accent, scale, delay, life] of [
    [1, c.teamHex, SUDO_APRICOT, 1.0, 0, 0.44],
    [-1, SUDO_APRICOT, c.teamHex, 0.9, 0.05, 0.4],
  ] as const) {
    kit.emit("fanBlades", now + delay, life, c.ox + c.ux * 0.3, 1.0, c.oy + c.uy * 0.3, hex, accent, {
      sx0: side * reach * spread * scale,
      sy0: reach * 0.5,
      sz0: reach * scale * 0.94,
      ry: c.yaw,
      p1: 5,
      p2: 1.15,
      p3: STROKE.slash,
    });
  }

  // Three thin rays from her hand open the fan the blades close.
  for (const [turn, length] of [
    [-0.62, 0.8],
    [0, 0.9],
    [0.62, 0.8],
  ] as const) {
    kit.emit("lances", now, 0.2, c.ox + c.ux * 0.4, 1.05, c.oy + c.uy * 0.4, c.teamHex, SUDO_APRICOT, {
      sx0: 0.45,
      sy0: 0.3,
      sz0: reach * length,
      ry: c.yaw + turn * half,
      p1: 1,
      p2: 1.1,
    });
  }

  // A few shards leave past the arc, in the direction of the sweep.
  for (let i = 0; i < kit.scaledCount(10); i++) {
    const a = c.yaw + (Math.random() - 0.5) * 2 * half * 0.9;
    const dx = Math.sin(a);
    const dz = Math.cos(a);
    const speed = 5 + Math.random() * 5;
    kit.sparks.emit(
      now + 0.08,
      i % 3 === 0 ? SparkKind.Streak : SparkKind.Diamond,
      c.ox + dx * reach * 0.98,
      0.7 + Math.random() * 0.8,
      c.oy + dz * reach * 0.98,
      dx * speed,
      0.6 + Math.random() * 1.4,
      dz * speed,
      i % 3 === 1 ? SUDO_APRICOT : c.teamHex,
      0.1 + Math.random() * 0.07,
      0.34 + Math.random() * 0.18,
      1.6,
    );
  }
  kit.lights.burst(now, c.ox + c.ux * reach * 0.55, 1.0, c.oy + c.uy * reach * 0.55, c.teamHex, 2.6, 1.7, 0.4, 0.02, 3);
  kit.lights.burst(now, c.ox + c.ux * reach * 0.9, 0.6, c.oy + c.uy * reach * 0.9, SUDO_APRICOT, 2.0, 1.1, 0.36, 0.04, 2);
}
