// VOLTY's self cast and his ultimate: the can is shaken until it blows. From the key press the emblem under him
// charges like a battery and bubbles climb; on the release the lid pops at the exact radius, bolts stand around
// him and the fizz goes up. The ultimate is the same picture at full size, with his bolt held over the crest.
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { bolt, fizz, mark, sheet, standingBolt, VOLTY_SPARK, VOLTY_WHITE } from "./fizz.ts";
import { BOLT, MARK, SHEET } from "./shaders.ts";

/** Above the crest of a star-jumping VOLTY. */
const OVERHEAD = 2.75;

export function selfAnticipation(kit: FxKit, now: number, c: CastShape, ultimate: boolean): void {
  const life = c.windup + 0.1;
  sheet(kit, now, life, c.ox, c.oy, ultimate ? 1.9 : 1.5, c.teamHex, SHEET.emblem, { ex0: 0, intensity: 1.0 });
  for (let i = 0; i < (ultimate ? 4 : 2); i++) {
    const a = (i / 4) * Math.PI * 2 + 0.6;
    mark(kit, now + i * 0.03, life, c.ox + Math.cos(a) * 0.8, 0.6, c.oy + Math.sin(a) * 0.8, 0.4, c.teamHex, MARK.bubbles, { vy: 1.4, seed: i + 11 });
  }
  kit.lights.burst(now, c.ox, 1.2, c.oy, VOLTY_SPARK, ultimate ? 3.4 : 2.8, ultimate ? 1.2 : 0.9, life + 0.1, c.windup * 0.8, 3);
}

export function selfRelease(kit: FxKit, now: number, c: CastShape, ultimate: boolean): void {
  const radius = Math.max(2.8, c.radius || 3.0);
  const bolts = ultimate ? 8 : 5;
  kit.kick(c.unitId, 0, 1, ultimate ? 6.5 : 4.5, ultimate ? 160 : 120);
  sheet(kit, now, ultimate ? 1.1 : 0.7, c.ox, c.oy, radius, c.teamHex, SHEET.lid, { flag: 1, intensity: ultimate ? 1.45 : 1.25 });
  sheet(kit, now + 0.08, 0.5, c.ox, c.oy, radius * 0.7, c.teamHex, SHEET.shock);
  for (let i = 0; i < bolts; i++) {
    const a = (i / bolts) * Math.PI * 2 + 0.3;
    const dx = Math.sin(a);
    const dz = Math.cos(a);
    // Out along the road to the rim, then up at the rim: the area's edge is where the bolts stand.
    bolt(kit, now + i * 0.012, 0.3, c.ox + dx * 0.6, c.oy + dz * 0.6, c.ox + dx * radius * 0.98, c.oy + dz * radius * 0.98, 0.5, 0.8, c.teamHex, BOLT.lightning, true);
    if (ultimate || i % 2 === 0) standingBolt(kit, now + 0.1 + i * 0.012, 0.26, c.ox + dx * radius * 0.96, c.oy + dz * radius * 0.96, 0.1, ultimate ? 2.1 : 1.6, 0.5, c.teamHex, BOLT.lightning, true);
  }
  mark(kit, now, 0.3, c.ox, 1.3, c.oy, ultimate ? 1.2 : 0.9, c.teamHex, MARK.pop, { grow: 1.6 });
  mark(kit, now + 0.05, ultimate ? 1.0 : 0.6, c.ox, OVERHEAD, c.oy, ultimate ? 0.62 : 0.42, c.teamHex, MARK.bolt, { vy: 0.25, intensity: 1.4 });
  for (let i = 0; i < (ultimate ? 6 : 3); i++) {
    const a = Math.random() * Math.PI * 2;
    const rr = radius * (0.3 + Math.random() * 0.55);
    mark(kit, now + 0.05 + i * 0.04, 0.8, c.ox + Math.cos(a) * rr, 0.7, c.oy + Math.sin(a) * rr, 0.5, c.teamHex, MARK.bubbles, { vy: 1.3, seed: i + 20 });
  }
  fizz(kit, now, c.ox, 0.6, c.oy, radius * 0.6, ultimate ? 30 : 18, c.teamHex, 2.6);
  kit.sparks.starFlare(now, c.ox, 1.3, c.oy, VOLTY_WHITE, ultimate ? 2.0 : 1.4, 0.14, 2.6);
  kit.lights.burst(now, c.ox, 1.3, c.oy, VOLTY_SPARK, radius + 2.5, ultimate ? 3.0 : 2.2, ultimate ? 0.7 : 0.45, 0.015, 5);
  kit.lights.burst(now + 0.06, c.ox, 0.4, c.oy, c.teamHex, radius + 1.5, 1.5, 0.6, 0.03, 3);
}
