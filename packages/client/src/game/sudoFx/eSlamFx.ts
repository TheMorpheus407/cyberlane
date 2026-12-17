// SUDO's E (`ripple`): her tail arches over her head and comes down on the aim point; a cracked seal marks the
// exact radius, a tall open dome stands over it and spikes rise along its rim
// (after her key image). The middle of the seal stays dark: targets stand there.
import type { CastShape } from "./castShape.ts";
import type { FxKit } from "./fxKit.ts";
import { CORE_WHITE, SUDO_APRICOT } from "./fxKit.ts";
import { SparkKind } from "./sparks.ts";
import { STROKE } from "./strokeShader.ts";

/** Key press to release: light gathers at her tail tip, and a ring closes on the aim point. */
export function eAnticipation(kit: FxKit, now: number, c: CastShape): void {
  const R = Math.max(0.8, c.radius);
  kit.sparks.starFlare(now, c.mx, c.mh, c.my, CORE_WHITE, 0.8, c.windup + 0.05, 2.2);
  kit.emit("spinners", now, c.windup + 0.06, c.ax, 0.14, c.ay, c.teamHex, SUDO_APRICOT, {
    sx0: R * 1.25,
    sy0: 0.5,
    sz0: R * 1.25,
    sx1: R * 0.98,
    sz1: R * 0.98,
    vry: 5,
    p1: now * 2.5,
    p2: 1.1,
    easePower: 2,
  });
  kit.lights.burst(now, c.ax, 0.8, c.ay, c.teamHex, 2.4, 0.9, c.windup + 0.12, c.windup * 0.8, 2);
}

export function eRelease(kit: FxKit, now: number, c: CastShape): void {
  const R = Math.max(0.8, c.radius);
  const dist = Math.max(0.6, Math.hypot(c.ax - c.ox, c.ay - c.oy));
  // A short hop while the tail comes over, landing with the slam.
  kit.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, lift: 0.34, tilt: 0.14, slide: 0.08, life: 0.4, attack: 0.35 });
  kit.kick(c.unitId, 0, 1, 5.5, 120);

  kit.emit("whips", now, 0.5, c.ox, 0, c.oy, c.teamHex, SUDO_APRICOT, {
    sx0: 1.3,
    sy0: 1.05,
    sz0: dist,
    sx1: 1.45,
    sy1: 1.15,
    sz1: dist,
    ry: c.yaw,
    p1: 5,
    p2: 1.15,
    p3: STROKE.slash,
    easePower: 3,
  });
  kit.emit("seals", now + 0.06, 1.3, c.ax, 0.095, c.ay, c.teamHex, SUDO_APRICOT, {
    sx0: R * 0.98,
    sy0: 1,
    sz0: R * 0.98,
    sx1: R * 1.02,
    sz1: R * 1.02,
    p1: 1,
    p2: 1.05,
    p3: 1,
  });
  kit.emit("domes", now + 0.06, 0.6, c.ax, 0.04, c.ay, c.teamHex, SUDO_APRICOT, {
    sx0: R * 1.0,
    sy0: R * 1.2,
    sz0: R * 1.0,
    sx1: R * 1.5,
    sy1: R * 2.4,
    sz1: R * 1.5,
    vry: -1.6,
    p1: 0,
    p2: 1.35,
    p3: 1,
    easePower: 3,
  });

  // Spikes stand up along the rim, the tall ones at the back where they cover nobody.
  const spikes = 9;
  for (let i = 0; i < spikes; i++) {
    const a = (i / spikes) * Math.PI * 2 + 0.3;
    const back = 0.5 - 0.5 * Math.sin(a);
    const height = (1.4 + 2.6 * back) * (0.8 + Math.random() * 0.4);
    kit.emit("lances", now + 0.06 + i * 0.008, 0.42, c.ax + Math.cos(a) * R * 1.02, 0.05, c.ay + Math.sin(a) * R * 1.02, i % 3 === 0 ? SUDO_APRICOT : c.teamHex, SUDO_APRICOT, {
      sx0: 0.42,
      sy0: 0.42,
      sz0: height * 0.5,
      sz1: height,
      rx: -Math.PI / 2,
      ry: a,
      p1: 1,
      p2: 1.1,
      easePower: 4,
    });
  }
  for (let i = 0; i < kit.scaledCount(10); i++) {
    const a = Math.random() * Math.PI * 2;
    kit.sparks.emit(
      now + 0.08,
      SparkKind.Diamond,
      c.ax + Math.cos(a) * R,
      0.4 + Math.random() * 0.6,
      c.ay + Math.sin(a) * R,
      Math.cos(a) * 1.5,
      3 + Math.random() * 4,
      Math.sin(a) * 1.5,
      i % 3 === 0 ? SUDO_APRICOT : c.teamHex,
      0.1 + Math.random() * 0.08,
      0.5 + Math.random() * 0.25,
      1.6,
      { gravity: 2.5 },
    );
  }
  kit.sparks.embers(now + 0.1, c.ax, c.ay, R, c.teamHex, SUDO_APRICOT, kit.scaledCount(8), 1.0, 0.3);
  kit.lights.burst(now + 0.06, c.ax, 1.1, c.ay, c.teamHex, 2.6, 1.8, 0.5, 0.015, 4);
  kit.lights.burst(now, c.ox, 1.3, c.oy, SUDO_APRICOT, 2.0, 1.0, 0.4, 0.015, 2);
}
