// LUX's self-cast and her ultimate: the ring-light crown. Wind-up: a thin ring of light in her team colour opens
// above her head between her raised arms. Release: the ring drops to the road and runs out to the Program's exact
// radius. The ultimate is the photograph of the whole fight: an iris closes over the area, then the flash, stage
// lamps come on behind the fight and the Lux eye stays on the road.
import { SparkKind } from "../sudoFx/sparks.ts";
import { GLYPH, SHUTTER_CLOSES } from "./glyphShader.ts";
import { GROUND } from "./groundShader.ts";
import { LIGHT } from "./lightShader.ts";
import type { LuxKit } from "./draw.ts";
import { onSocket } from "./draw.ts";
import { sparkle } from "./marks.ts";
import { LUX_CHAMPAGNE, LUX_GOLD, LUX_PEARL } from "./palette.ts";
import { LUX_SOCKET_HEIGHT } from "./sockets.ts";

/** Height of the crown above the top of her head, metres. */
const CROWN_LIFT = 0.3;
/** Seconds from the release to the flash: the time the iris takes to close. */
const ULTIMATE_FLASH = 0.16;
/** Seconds after the flash at which the Lux eye appears on the road: once the pool's flash has gone. */
const EYE_AFTER_FLASH = 0.14;
/** Stage lamps of the ultimate: angle on the area's rim (PI/2 = away from the camera) and lean. */
const STAGE_LAMPS: readonly { angle: number; lean: number }[] = [
  { angle: Math.PI * 0.2, lean: -0.14 },
  { angle: Math.PI * 0.4, lean: -0.05 },
  { angle: Math.PI * 0.6, lean: 0.05 },
  { angle: Math.PI * 0.8, lean: 0.14 },
];

function crownRing(kit: LuxKit, now: number, life: number, unitId: number, ox: number, oy: number, teamHex: number, from: number, to: number, held: boolean): void {
  kit.emit("flatGlyphs", now, life, 0, CROWN_LIFT, 0, teamHex, LUX_CHAMPAGNE, {
    ...onSocket(unitId, "headTop", ox, LUX_SOCKET_HEIGHT.headTop, oy),
    sx0: from,
    sy0: 1,
    sz0: from,
    sx1: to,
    sz1: to,
    p1: GLYPH.ring,
    p2: 1.8,
    p3: held ? 1 : 0,
    ex1: 1.6,
    ex3: 1,
    easePower: 2,
  });
}

/** From the key press to the release: the crown opens over her head and light gathers on her. */
export function crownAnticipation(kit: LuxKit, now: number, unitId: number, ox: number, oy: number, teamHex: number, windup: number, ultimate: boolean): void {
  crownRing(kit, now, windup + 0.05, unitId, ox, oy, teamHex, 0.14, ultimate ? 0.62 : 0.46, true);
  // She rises onto her toes while the ring opens.
  kit.motion.push(unitId, now, { dirX: 0, dirZ: 1, lift: ultimate ? 0.16 : 0.08, life: windup + 0.1, attack: 0.9 });
  kit.lights.burst(now, ox, 2.1, oy, teamHex, ultimate ? 3.2 : 2.6, ultimate ? 0.78 : 0.54, windup + 0.2, windup * 0.7, 3);
}

/** The release. `radius` is the Program's area. */
export function crownPeak(kit: LuxKit, now: number, unitId: number, ox: number, oy: number, radius: number, teamHex: number, ultimate: boolean): void {
  const r = Math.max(2.8, radius || 3.0);
  const hold = ultimate ? 1.15 : 0.7;
  kit.motion.push(unitId, now, { dirX: 0, dirZ: 1, lift: ultimate ? 0.24 : 0.12, life: hold * 0.7, attack: 0.12 });
  crownRing(kit, now, hold, unitId, ox, oy, teamHex, ultimate ? 0.62 : 0.46, ultimate ? 0.7 : 0.5, false);

  // Her one perfect circle: it lands on the road and runs out to the radius, where it stays.
  kit.emit("flatGlyphs", now, ultimate ? 1.5 : 0.9, ox, 0.1, oy, teamHex, LUX_CHAMPAGNE, {
    sx0: 0.5,
    sy0: 1,
    sz0: 0.5,
    sx1: r * 1.1,
    sz1: r * 1.1,
    p1: GLYPH.ring,
    p2: 1.7,
    ex1: 0.7,
    ex2: 1,
    easePower: 7,
  });

  if (!ultimate) {
    kit.emit("ground", now, 0.7, ox, 0.09, oy, teamHex, LUX_CHAMPAGNE, { sx0: r, sy0: 1, sz0: r, p1: GROUND.pool, p2: 1.2 });
    sparkle(kit, now, ox, LUX_SOCKET_HEIGHT.headTop + CROWN_LIFT, oy, 0.9);
    kit.lights.burst(now, ox, 1.4, oy, LUX_PEARL, r, 0.96, 0.5, 0.02, 4);
    kit.sparks.embers(now, ox, oy, r * 0.9, LUX_PEARL, LUX_CHAMPAGNE, kit.scaledCount(10), 1.2, 0.22);
    return;
  }

  kit.emit("flatGlyphs", now, ULTIMATE_FLASH + 0.2, ox, 0.105, oy, teamHex, LUX_CHAMPAGNE, {
    sx0: r * 1.1,
    sy0: 1,
    sz0: r * 1.1,
    vry: 2.2,
    p1: GLYPH.shutter,
    p2: 1.3,
    ex0: SHUTTER_CLOSES,
    ex1: 0.5,
    ex2: 1,
    ex3: 0.3,
  });
  kit.schedule(now + ULTIMATE_FLASH, (at) => ultimateFlash(kit, at, ox, oy, r, teamHex, hold));
}

/** The flash of the ultimate and what it leaves standing. */
function ultimateFlash(kit: LuxKit, now: number, ox: number, oy: number, r: number, teamHex: number, hold: number): void {
  kit.emit("ground", now, hold, ox, 0.09, oy, teamHex, LUX_CHAMPAGNE, { sx0: r, sy0: 1, sz0: r, p1: GROUND.pool, p2: 1.5 });
  // The Lux eye on the road in front of her: behind her it lies under her own body and health bar as the camera sees them.
  kit.schedule(now + EYE_AFTER_FLASH, (at) => {
    // A quad on the road shows its +V toward the camera; turned over (negative depth) the eye stands upright.
    kit.emit("flatGlyphs", at, hold + 0.5, ox, 0.11, oy + r * 0.56, teamHex, LUX_GOLD, {
      sx0: r * 0.42,
      sy0: 1,
      sz0: -r * 0.42,
      sx1: r * 0.5,
      sz1: -r * 0.5,
      p1: GLYPH.eye,
      p2: 1.7,
      ex1: 1.5,
      ex2: 1,
      easePower: 4,
    });
  });
  STAGE_LAMPS.forEach((lamp, i) => {
    kit.emit("cones", now + i * 0.04, hold * 0.9, ox + Math.cos(lamp.angle) * r * 0.9, 0.02, oy - Math.sin(lamp.angle) * r * 0.9, teamHex, LUX_CHAMPAGNE, {
      sx0: 0.75,
      sy0: 7,
      sz0: 0.75,
      rz: lamp.lean,
      p1: LIGHT.cone,
      p2: 1.5,
    });
  });
  sparkle(kit, now, ox, 2.3, oy, 1.7, 0.18);
  for (let i = 0; i < kit.scaledCount(26); i++) {
    // Glitter leaves from the sides and the back of the ring; the near edge stays clear.
    const a = Math.PI * (i / 26) + (Math.random() - 0.5) * 0.4;
    const speed = 3 + Math.random() * 4;
    kit.sparks.emit(
      now,
      i % 3 === 0 ? SparkKind.Streak : SparkKind.Diamond,
      ox + Math.cos(a) * r,
      0.4 + Math.random() * 1.2,
      oy - Math.sin(a) * r * 0.9,
      Math.cos(a) * speed,
      1.5 + Math.random() * 2.5,
      -Math.sin(a) * speed,
      i % 3 === 0 ? LUX_PEARL : LUX_CHAMPAGNE,
      0.1 + Math.random() * 0.08,
      0.5 + Math.random() * 0.3,
      1.7,
      { gravity: 2.5, drag: 2.2 },
    );
  }
  kit.sparks.embers(now, ox, oy, r * 1.2, LUX_PEARL, LUX_CHAMPAGNE, kit.scaledCount(22), 1.5, 0.22);
  kit.lights.burst(now, ox, 2.0, oy, LUX_PEARL, r * 1.6, 1.56, 0.5, 0.01, 4);
  kit.lights.burst(now, ox - r, 1.4, oy - r * 0.3, LUX_PEARL, r, 0.9, hold, 0.02, 4);
  kit.lights.burst(now, ox + r, 1.4, oy - r * 0.3, LUX_PEARL, r, 0.9, hold, 0.02, 4);
}
