// SUDO's ultimate (`pulse`) and her smaller self-cast: a crown that ignites over her, then a dome of wide arches
// over the exact-radius seal.
// The dome is built to be fought in: its arches stand behind and beside the fight and only skim the ground in
// front, the seal stands back inside every team ring, and nothing is drawn beyond the lane's near edge.
import type { FxKit } from "./fxKit.ts";
import { CORE_WHITE, SUDO_APRICOT } from "./fxKit.ts";
import { SparkKind } from "./sparks.ts";
import { STROKE } from "./strokeShader.ts";

/** One arch: where its crown points (0 = toward the camera, PI = away), its ellipse and height relative to the radius. */
interface Arch {
  yaw: number;
  wide: number;
  deep: number;
  tall: number;
  /** Sideways lean, so the arches cross each other instead of nesting. */
  lean: number;
  /** Slow turn while it stands, rad/s. */
  turn: number;
  /** Seconds after the release at which it starts to sweep in. */
  delay: number;
  warm: boolean;
}

const ULTIMATE_ARCHES: readonly Arch[] = [
  { yaw: Math.PI, wide: 1.9, deep: 1.25, tall: 1.15, lean: 0.1, turn: 0.25, delay: 0, warm: false },
  { yaw: Math.PI + 1.05, wide: 1.6, deep: 1.4, tall: 0.8, lean: -0.3, turn: -0.35, delay: 0.03, warm: false },
  { yaw: Math.PI - 1.05, wide: 1.6, deep: 1.4, tall: 0.9, lean: 0.32, turn: 0.3, delay: 0.05, warm: true },
  { yaw: Math.PI + 0.25, wide: 1.25, deep: 0.95, tall: 1.55, lean: -0.22, turn: -0.2, delay: 0.08, warm: false },
  { yaw: 0, wide: 1.8, deep: 1.1, tall: 0.1, lean: 0, turn: 0.15, delay: 0.02, warm: false },
];
const SELF_ARCHES: readonly Arch[] = [
  { yaw: Math.PI, wide: 1.5, deep: 1.1, tall: 0.95, lean: 0.15, turn: 0.3, delay: 0, warm: false },
  { yaw: Math.PI - 0.9, wide: 1.3, deep: 1.2, tall: 0.75, lean: -0.25, turn: -0.3, delay: 0.04, warm: true },
];

// The crown rides the tail she coils over her head in `cast_self`; further up it covered the unit behind her.
const CROWN_HEIGHT = 2.45;
const CROWN_BACK = 0.35;

/** From the key press to the release: the crown spins up over her head and light gathers on her. */
export function selfCastAnticipation(kit: FxKit, now: number, unitId: number, ox: number, oy: number, teamHex: number, windup: number, ultimate: boolean): void {
  kit.emit("spinners", now, windup + 0.12, ox, CROWN_HEIGHT, oy - CROWN_BACK, teamHex, SUDO_APRICOT, {
    sx0: 0.3,
    sy0: 1.0,
    sz0: 0.3,
    sx1: ultimate ? 1.25 : 0.9,
    sz1: ultimate ? 1.25 : 0.9,
    rx: 0.16,
    vry: 6.0,
    p1: now * 2.5,
    p2: 1.25,
    ex0: 0.5,
    easePower: 2.0,
  });
  // She rises off the road while the crown spins up.
  kit.motion.push(unitId, now, { dirX: 0, dirZ: 1, lift: ultimate ? 0.22 : 0.12, life: windup + 0.1, attack: 0.9 });
  kit.lights.burst(now, ox, 1.5, oy, teamHex, ultimate ? 3.4 : 2.8, ultimate ? 1.2 : 0.9, windup + 0.2, windup * 0.7, 3);
  kit.sparks.starFlare(now, ox, CROWN_HEIGHT, oy - CROWN_BACK, CORE_WHITE, ultimate ? 1.0 : 0.7, windup + 0.06, 2.2);
}

/** The release: seal on the ground at the exact radius, the dome's arches, the crown, shards outward. */
export function selfCastPeak(kit: FxKit, now: number, unitId: number, ox: number, oy: number, radius: number, teamHex: number, ultimate: boolean): void {
  const R = Math.max(2.8, radius || 3.0);
  const hold = ultimate ? 1.15 : 0.7;
  // She hangs in the air for the pulse and settles.
  kit.motion.push(unitId, now, { dirX: 0, dirZ: 1, lift: ultimate ? 0.34 : 0.18, life: hold * 0.7, attack: 0.12 });

  kit.emit("seals", now, ultimate ? 1.6 : 0.95, ox, 0.095, oy, teamHex, SUDO_APRICOT, {
    sx0: R * 0.98,
    sy0: 1.0,
    sz0: R * 0.98,
    sx1: R * 1.02,
    sz1: R * 1.02,
    vry: 0.36,
    p1: 0,
    p2: 1.15,
    p3: 1.0,
  });

  for (const a of ultimate ? ULTIMATE_ARCHES : SELF_ARCHES) {
    kit.emit("domeArcs", now + a.delay, hold, ox, 0.02, oy, a.warm ? SUDO_APRICOT : teamHex, a.warm ? 0xffe4c4 : SUDO_APRICOT, {
      sx0: R * a.wide * 0.8,
      sy0: R * a.tall * 0.7,
      sz0: R * a.deep * 0.8,
      sx1: R * a.wide,
      sy1: R * a.tall,
      sz1: R * a.deep,
      ry: a.yaw,
      rz: a.lean,
      vry: a.turn,
      p1: 4.4,
      p2: 1.15,
      p3: STROKE.sweep,
      ex1: oy,
      ex2: R * 1.18,
      ex3: 1,
      easePower: 4.0,
    });
  }

  kit.emit("spinners", now, hold, ox, CROWN_HEIGHT, oy - CROWN_BACK, teamHex, SUDO_APRICOT, {
    sx0: ultimate ? 1.25 : 0.9,
    sy0: 1.0,
    sz0: ultimate ? 1.25 : 0.9,
    sx1: ultimate ? 1.45 : 1.1,
    sz1: ultimate ? 1.45 : 1.1,
    rx: 0.16,
    vry: 4.6,
    p1: now * 2.8,
    p2: 1.35,
    ex0: 0.85,
  });
  kit.sparks.starFlare(now, ox, CROWN_HEIGHT, oy - CROWN_BACK, CORE_WHITE, ultimate ? 1.6 : 1.1, 0.16, 2.4);

  const shards = ultimate ? 30 : 16;
  for (let i = 0; i < kit.scaledCount(shards); i++) {
    // Shards leave from the sides and the back of the ring; the near edge stays clear.
    const a = Math.PI * (1.0 + i / shards) + (Math.random() - 0.5) * 0.5;
    const rr = R * (1.0 + Math.random() * 0.5);
    const speed = 6.0 + Math.random() * 6.0;
    kit.sparks.emit(
      now,
      i % 3 === 0 ? SparkKind.Streak : SparkKind.Diamond,
      ox + Math.cos(a) * rr * 1.15,
      0.55 + Math.random() * 1.5,
      oy + Math.sin(a) * rr * 0.9,
      Math.cos(a) * speed,
      1.2 + Math.random() * 2.5,
      Math.sin(a) * speed,
      i % 3 === 0 ? SUDO_APRICOT : teamHex,
      0.2 + Math.random() * 0.16,
      0.5 + Math.random() * 0.26,
      1.6,
    );
  }
  kit.sparks.embers(now, ox, oy, R * 1.4, teamHex, SUDO_APRICOT, kit.scaledCount(ultimate ? 26 : 12), 1.5, 0.22);

  kit.lights.burst(now, ox - R * 1.3, 1.5, oy - R * 0.2, teamHex, R * 1.1, ultimate ? 2.0 : 1.4, hold, 0.02, 4);
  kit.lights.burst(now, ox + R * 1.3, 1.5, oy - R * 0.2, teamHex, R * 1.1, ultimate ? 2.0 : 1.4, hold, 0.02, 4);
  kit.lights.burst(now, ox, 1.2, oy - R * 0.9, SUDO_APRICOT, R * 0.9, ultimate ? 1.4 : 0.9, hold * 0.8, 0.02, 3);
}
