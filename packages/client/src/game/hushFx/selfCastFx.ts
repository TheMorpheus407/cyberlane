// HUSH's self casts and his ultimate: he seals both arms across the respirator, then opens them wide. A frame
// closes on him while five flames light one by one over his head; on the release five monoliths stand up behind
// him in a row, each with a flame on it, the road carries the exact radius and a square wave runs out to it.
// Everything tall stands behind the fight, as the row of candles stands behind an altar; the area itself stays open.
import type { FxKit } from "../sudoFx/fxKit.ts";
import { FLAME_COUNT, flameRow } from "./layout.ts";
import { HUSH_BONE, HUSH_CANDLE, PLATE, SLAB } from "./palette.ts";
import { candleLight, chips, dust, embers, flames, slab, standing } from "./shapes.ts";

/** Height of the row of lights over his head (he stands 2.3 m). */
const CROWN = 2.62;

/** Key press to release: the frame closes on him and the five lights count in. */
export function selfCastAnticipation(fx: FxKit, now: number, unitId: number, ox: number, oy: number, teamHex: number, windup: number, ultimate: boolean): void {
  standing(fx, now, windup + 0.05, ox, 0.02, oy, ultimate ? 2.6 : 2.1, 2.9, 0, teamHex, ultimate ? 0.5 : 0.6, { p1: SLAB.frame, ex0: 0.12, easePower: 2.2 });
  flames(fx, now, flameRow(ox, oy, 1, 0, 0.34), teamHex, { height: 0.4, base: CROWN, life: windup + 0.14, lightOver: (windup / (windup + 0.14)) * 0.95, lightOrder: "inOrder" });
  // He draws himself in: no lift, only a breath of a lean back before he opens.
  fx.motion.push(unitId, now, { dirX: 0, dirZ: -1, tilt: 0.03, life: windup + 0.1, attack: 0.9 });
  fx.lights.burst(now, ox, 1.6, oy, HUSH_CANDLE, ultimate ? 3.4 : 2.8, ultimate ? 1.2 : 0.9, windup + 0.2, windup * 0.8, 3);
}

/** The release. `radius` is the area the cast acts on; without one the picture keeps to his own reach. */
export function selfCastRelease(fx: FxKit, now: number, unitId: number, ox: number, oy: number, radius: number, teamHex: number, ultimate: boolean): void {
  const R = Math.max(2.6, radius || 2.8);
  const hold = ultimate ? 1.25 : 0.8;
  fx.motion.push(unitId, now, { dirX: 0, dirZ: 1, tilt: 0.04, lift: 0.03, life: 0.5, attack: 0.2 });
  fx.kick(unitId, 0, 1, ultimate ? 6.5 : 4.2, ultimate ? 160 : 120);

  // The frame he stood in opens outward and is gone.
  standing(fx, now, 0.3, ox, 0.02, oy, 1.3, 2.9, 0, teamHex, 1.9, { p1: SLAB.frame, ex0: 0.12, ex3: 1, easePower: 3.5 });
  fx.emit("hushPlates", now, hold + 0.5, ox, 0.09, oy, teamHex, HUSH_BONE, { sx0: R * 2, sy0: 1, sz0: R * 2, p1: PLATE.circle, p2: 1.3, ex0: 1 });

  // Five monoliths behind him, the middle one the tallest; a flame stands on each.
  const spacing = Math.min(1.5, (R * 1.7) / (FLAME_COUNT - 1));
  const back = oy - Math.min(R * 0.72, 2.6);
  const row = flameRow(ox, back, 1, 0, spacing);
  row.forEach((pt, i) => {
    const mid = 1 - Math.abs(i - 2) / 2;
    const hgt = (ultimate ? 2.3 : 1.3) + (ultimate ? 1.2 : 0.6) * mid;
    const delay = Math.abs(i - 2) * 0.045;
    fx.schedule(now + delay, (at) => {
      slab(fx, at, hold, pt.x, 0.02, pt.z, ultimate ? 0.9 : 0.6, hgt, 0.5, 0, teamHex, { sy0: 0.1, sy1: hgt, easePower: 5, ex3: 1, p2: 1.2 });
      fx.emit("hushFlames", at + 0.06, hold - 0.06, pt.x, hgt + 0.02, pt.z, teamHex, HUSH_CANDLE, { sx0: (ultimate ? 1.1 : 0.7) * 0.72, sy0: ultimate ? 1.1 : 0.7, sz0: 1, rx: -0.38, p2: 1.35, ex0: i * 0.37, ex1: 0.08, ex2: 0.8 + 0.03 * i });
      candleLight(fx, at, pt.x, hgt * 0.6, pt.z + 0.5, 3.0, ultimate ? 1.5 : 1.0, hold, 0.03, 2);
    });
  });
  // The lights over his own head flare once and go out from the outside in.
  flames(fx, now, flameRow(ox, oy, 1, 0, 0.38), teamHex, { height: 0.56, base: CROWN, life: 0.7, outFrom: 0.45, outOver: 0.3, outOrder: "outsideIn", intensity: 1.5 });

  if (ultimate) {
    // The grille over the whole area for the length of a breath, then the cracks it leaves.
    fx.emit("hushPlates", now + 0.05, 1.2, ox, 0.092, oy, teamHex, HUSH_BONE, { sx0: R * 1.8, sy0: 1, sz0: R * 1.8, p1: PLATE.crack, p2: 1.0, ex0: R * 0.25, ex1: 0.3 });
    chips(fx, now, ox, 1.2, oy, 0, 0, 16, teamHex, 6.5, 2.0);
  }
  dust(fx, now, ox, oy, R, ultimate ? 18 : 10);
  embers(fx, now + 0.15, ox, oy, R * 0.9, ultimate ? 22 : 10, teamHex, ultimate ? 1.8 : 1.2, 0.3);
  candleLight(fx, now, ox, 1.4, oy, R + 2.2, ultimate ? 2.6 : 1.8, hold * 0.7, 0.012, 5);
  fx.lights.burst(now, ox, 0.5, oy, teamHex, R + 0.8, 1.1, 0.5, 0.02, 3);
}
