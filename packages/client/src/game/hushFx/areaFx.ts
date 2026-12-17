// HUSH's area casts: both palms raised overhead and pressed down onto the ground. A grille hangs over the aim
// point for the wind-up and comes down on the release; the round mark on the road carries the exact radius, and
// five candles light on its rim. Nothing solid stands inside the area: targets stand there.
import type { FxKit } from "../sudoFx/fxKit.ts";
import type { CastShape } from "../sudoFx/castShape.ts";
import { FLAME_COUNT, rimPoints } from "./layout.ts";
import { HUSH_BONE, HUSH_CANDLE, PLATE, SLAB } from "./palette.ts";
import { candleLight, dust, embers, flames, flashShare, slab } from "./shapes.ts";

/** Height the grille hangs at before it is pressed down, and the seconds its fall takes. */
const HANG = 2.7;
const FALL = 0.09;

function grille(fx: FxKit, now: number, life: number, c: CastShape, size: number, y: number, vy: number, lit: number, held: boolean): void {
  // An upright quad laid flat: its foot edge is moved back by half its size so that it lies centred on the aim point.
  fx.emit("hushPanels", now, life, c.ax, y, c.ay + size * 0.5, c.teamHex, HUSH_BONE, { sx0: size, sy0: size, sz0: 1, rx: -Math.PI / 2, vy, p1: SLAB.grille, p2: 1.1, p3: held ? 1 : 0, ex0: size / 7, ex1: lit, ex2: 0.8, ex3: held ? 0 : flashShare(life) });
}

/** Key press to release: the ring closes to the exact radius while the grille hangs dark above it. */
export function areaAnticipation(fx: FxKit, now: number, c: CastShape): void {
  const R = Math.max(0.8, c.radius);
  fx.emit("hushPlates", now, c.windup + 0.08, c.ax, 0.088, c.ay, c.teamHex, HUSH_BONE, { sx0: R * 2, sy0: 1, sz0: R * 2, p1: PLATE.circle, p2: 0.95 });
  grille(fx, now, c.windup + 0.01, c, R * 1.25, HANG, 0, 0.25, true);
  fx.lights.burst(now, c.ax, 1.6, c.ay, HUSH_CANDLE, R + 1.2, 0.8, c.windup + 0.12, c.windup * 0.8, 2);
  // His arms go up: he rises onto his toes by a finger's width and is pressed back down with the cast.
  fx.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, lift: 0.05, life: c.windup + 0.06, attack: 0.85 });
}

export function areaRelease(fx: FxKit, now: number, c: CastShape): void {
  const R = Math.max(0.8, c.radius);
  fx.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, tilt: 0.07, slide: 0.04, life: 0.45, attack: 0.18 });
  fx.kick(c.unitId, 0, 1, 5.2, 130);

  grille(fx, now, FALL, c, R * 1.25, HANG, -(HANG - 0.12) / FALL, 1, false);
  fx.schedule(now + FALL, (at) => {
    fx.emit("hushPlates", at, 1.4, c.ax, 0.09, c.ay, c.teamHex, HUSH_BONE, { sx0: R * 2, sy0: 1, sz0: R * 2, p1: PLATE.circle, p2: 1.3, ex0: 1 });
    fx.emit("hushPlates", at, 1.1, c.ax, 0.092, c.ay, c.teamHex, HUSH_BONE, { sx0: R * 1.7, sy0: 1, sz0: R * 1.7, p1: PLATE.crack, p2: 1.0, ex0: R * 0.22, ex1: 0.35 });
    // Four low posts at the corners of the square let into the round, behind and beside whoever stands inside.
    for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]] as const) {
      const hgt = sz < 0 ? 1.5 : 0.5;
      slab(fx, at, 0.6, c.ax + sx * R * 0.66, 0.02, c.ay + sz * R * 0.66, 0.3, hgt, 0.3, 0, c.teamHex, { sy0: 0.08, sy1: hgt, easePower: 4, ex3: 1, p2: 1.2 });
    }
    flames(fx, at, rimPoints(c.ax, c.ay, R * 1.0, FLAME_COUNT), c.teamHex, { height: 0.95, base: 0.05, life: 1.25, lightOver: 0.16, lightOrder: "inOrder", outFrom: 0.62, outOver: 0.22, outOrder: "inOrder" });
    dust(fx, at, c.ax, c.ay, R * 1.1, 14);
    embers(fx, at + 0.1, c.ax, c.ay, R, 9, c.teamHex, 1.3, 0.25);
    candleLight(fx, at, c.ax, 1.0, c.ay, R + 1.8, 2.1, 0.55, 0.012, 4);
    fx.lights.burst(at, c.ax, 0.5, c.ay, c.teamHex, R + 0.8, 1.0, 0.4, 0.02, 2);
  });
}
