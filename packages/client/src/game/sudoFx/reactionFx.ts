// What happens to SUDO rather than what she casts: taking a hit, scoring a kill, dying
// (each after its own key image).
// In all three the figure concerned has to stay the easiest thing to find: the guard arc stands beside her, the
// kill seal shows its emblem under the fallen target, the death seal is dark and its shards leave outward.
import type { FxKit } from "./fxKit.ts";
import { CORE_WHITE, SUDO_APRICOT } from "./fxKit.ts";
import { SparkKind } from "./sparks.ts";
import { STROKE } from "./strokeShader.ts";

const KILL_GOLD = 0xffcf5c;
const BREAK_RED = 0xff3b5c;
const GLITCH_VIOLET = 0x9e1eff;

/**
 * A hit on SUDO from direction (`dx`, `dy`) (attacker to her): a guard arc in the attacker's colour on the struck
 * side, the tracer that ran into it, a small star where they met, sparks glancing off along the arc.
 */
export function takeHit(kit: FxKit, now: number, unitId: number, sx: number, sh: number, sy: number, dx: number, dy: number, attackerHex: number, heavy: boolean): void {
  const l = Math.hypot(dx, dy) || 1;
  const ux = dx / l;
  const uy = dy / l;
  const toAttacker = Math.atan2(-ux, -uy);
  // Her hit clip throws the chest back; the effect layer only adds the slide away from the attacker.
  kit.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.2 : 0.12, life: 0.26, attack: 0.2 });
  const size = heavy ? 1.15 : 1.0;
  const guard = 1.05 * size;
  const ix = sx - ux * guard;
  const iy = sy - uy * guard;

  for (const [radius, lift, life] of [
    [guard, 0, 0.32],
    [guard * 1.22, 0.12, 0.24],
  ] as const) {
    kit.emit("wisps", now, life, sx, sh + lift, sy, attackerHex, CORE_WHITE, {
      sx0: radius * 0.9,
      sy0: 1,
      sz0: radius * 0.9,
      sx1: radius * 1.12,
      sz1: radius * 1.12,
      ry: toAttacker,
      p1: 6,
      p2: 1.2,
      p3: STROKE.ribbon,
      easePower: 3,
    });
  }
  if (l > 1.6 && l < 11) {
    kit.emit("lances", now, 0.22, sx - ux * (l - 0.4), sh, sy - uy * (l - 0.4), attackerHex, CORE_WHITE, {
      sx0: 0.4 * size,
      sy0: 0.32 * size,
      sz0: l - 0.4 - guard,
      ry: Math.atan2(ux, uy),
      p1: 1,
      p2: 1.1,
    });
  }
  kit.emit("starbursts", now, 0.26, ix, sh, iy, attackerHex, CORE_WHITE, {
    sx0: 0.4 * size,
    sy0: 0.36 * size,
    sz0: 0.4 * size,
    sx1: 0.95 * size,
    sy1: 0.8 * size,
    sz1: 0.95 * size,
    rx: Math.PI * 0.34,
    ry: toAttacker,
    rz: 0.22,
    vrz: 0.5,
    p2: 1.0,
    easePower: 3.4,
  });
  kit.sparks.starFlare(now, ix, sh, iy, CORE_WHITE, 0.9 * size, 0.11, 2.3);

  for (let i = 0; i < kit.scaledCount(heavy ? 10 : 7); i++) {
    const side = i % 2 === 0 ? 1 : -1;
    const speed = 6 + Math.random() * 6;
    kit.sparks.emit(
      now,
      SparkKind.Streak,
      ix,
      sh + (Math.random() - 0.5) * 0.3,
      iy,
      (uy * side - ux * 0.35) * speed,
      0.4 + Math.random() * 1.8,
      (-ux * side - uy * 0.35) * speed,
      attackerHex,
      0.07 + Math.random() * 0.04,
      0.26 + Math.random() * 0.14,
      1.6,
    );
  }
  kit.lights.burst(now, ix, sh, iy, attackerHex, 2.0, heavy ? 1.4 : 1.1, 0.28, 0.015, 3);
}

/** A kill by SUDO at the victim's place: the gold seal with her emblem on the road, a slim column, a ring high above. */
export function kill(kit: FxKit, now: number, vx: number, vy: number, teamHex: number): void {
  kit.emit("seals", now, 1.6, vx, 0.095, vy, teamHex, KILL_GOLD, {
    sx0: 1.7,
    sy0: 1,
    sz0: 1.7,
    sx1: 2.5,
    sz1: 2.5,
    vry: 0.3,
    p1: 5,
    p2: 1.15,
    p3: 1,
    ex0: 0,
    easePower: 4,
  });
  kit.emit("columns", now, 0.8, vx, 0.05, vy, teamHex, KILL_GOLD, {
    sx0: 0.95,
    sy0: 9,
    sz0: 0.95,
    sx1: 0.45,
    sy1: 12,
    sz1: 0.45,
    vry: 3,
    p1: 2,
    p2: 1.0,
    p3: 1,
  });
  // The ring hangs far above the credit text that appears over the victim.
  kit.emit("spinners", now, 0.9, vx, 6.2, vy - 0.6, KILL_GOLD, SUDO_APRICOT, {
    vy: 0.9,
    sx0: 0.5,
    sy0: 1,
    sz0: 0.5,
    sx1: 0.95,
    sz1: 0.95,
    vry: 5,
    p1: now * 2.8,
    p2: 1.25,
    p3: 2,
    ex0: 0.6,
    easePower: 3,
  });
  kit.emit("starbursts", now, 0.36, vx, 2.6, vy - 0.3, KILL_GOLD, CORE_WHITE, {
    sx0: 0.6,
    sy0: 0.6,
    sz0: 0.6,
    sx1: 1.5,
    sy1: 1.2,
    sz1: 1.5,
    rx: Math.PI * 0.26,
    ry: 0.4,
    vrz: 0.5,
    p2: 1.0,
    easePower: 3.2,
  });
  for (let i = 0; i < kit.scaledCount(16); i++) {
    const a = (i / 16) * Math.PI * 2 + (Math.random() - 0.5) * 0.3;
    const rr = 1.5 + Math.random() * 0.8;
    kit.sparks.emit(
      now,
      i % 3 === 0 ? SparkKind.Streak : SparkKind.Diamond,
      vx + Math.cos(a) * rr,
      0.5 + Math.random() * 1.4,
      vy + Math.sin(a) * rr,
      Math.cos(a) * (2 + Math.random() * 3),
      3 + Math.random() * 4,
      Math.sin(a) * (2 + Math.random() * 3),
      i % 2 === 0 ? KILL_GOLD : teamHex,
      0.12 + Math.random() * 0.08,
      0.7 + Math.random() * 0.3,
      1.6,
      { gravity: -1.2, drag: 0.6 },
    );
  }
  kit.sparks.embers(now, vx, vy, 2.0, KILL_GOLD, teamHex, kit.scaledCount(14), 1.5, 0.22);
  kit.lights.burst(now, vx, 1.5, vy, KILL_GOLD, 2.8, 1.9, 0.9, 0.015, 4);
}

/** SUDO falls: a dark broken seal under her, thin spikes and shards in the break colour leaving from its rim. */
export function death(kit: FxKit, now: number, sx: number, sy: number, teamHex: number): void {
  const R = 2.1;
  kit.emit("seals", now, 1.7, sx, 0.095, sy, BREAK_RED, teamHex, {
    sx0: R * 0.8,
    sy0: 1,
    sz0: R * 0.8,
    sx1: R,
    sz1: R,
    p1: 5,
    p2: 0.8,
    p3: 1,
    ex0: 2,
    easePower: 3,
  });
  const spikes = 7;
  for (let i = 0; i < spikes; i++) {
    const a = (i / spikes) * Math.PI * 2 + 0.5;
    const back = 0.5 - 0.5 * Math.sin(a);
    kit.emit("lances", now + i * 0.02, 0.5, sx + Math.cos(a) * R * 0.92, 0.05, sy + Math.sin(a) * R * 0.92, i % 3 === 0 ? GLITCH_VIOLET : BREAK_RED, BREAK_RED, {
      sx0: 0.3,
      sy0: 0.3,
      sz0: 0.4,
      sz1: 1.0 + 1.6 * back,
      rx: -Math.PI / 2,
      ry: a,
      p1: 1,
      p2: 0.95,
      easePower: 4,
    });
  }
  for (let i = 0; i < kit.scaledCount(14); i++) {
    const a = Math.random() * Math.PI * 2;
    const rr = R * (0.85 + Math.random() * 0.4);
    kit.sparks.emit(
      now,
      i % 4 === 0 ? SparkKind.Streak : SparkKind.Diamond,
      sx + Math.cos(a) * rr,
      0.3 + Math.random() * 1.0,
      sy + Math.sin(a) * rr,
      Math.cos(a) * (1.5 + Math.random() * 2.5),
      1.5 + Math.random() * 3,
      Math.sin(a) * (1.5 + Math.random() * 2.5),
      i % 3 === 0 ? GLITCH_VIOLET : BREAK_RED,
      0.09 + Math.random() * 0.07,
      0.7 + Math.random() * 0.4,
      1.3,
      { gravity: -0.6, drag: 1.2 },
    );
  }
  kit.sparks.embers(now, sx, sy, R, BREAK_RED, GLITCH_VIOLET, kit.scaledCount(12), 1.5, 0.26);
  kit.lights.burst(now, sx, 1.0, sy, BREAK_RED, 2.6, 1.3, 1.0, 0.02, 4);
}
