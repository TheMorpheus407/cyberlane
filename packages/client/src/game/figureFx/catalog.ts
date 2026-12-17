// Pure catalog of all ten Operatives' attack & cast visual profiles (no DOM, no three.js).
import type { BurstKind, CastKind, FigureFxId, FigureFxProfile } from "./types.ts";
import { AFK_FX } from "./afk.ts";
import { HALO_FX } from "./halo.ts";
import { HUSH_FX } from "./hush.ts";
import { LUX_FX } from "./lux.ts";
import { MAGPIE_FX } from "./magpie.ts";
import { MVP_FX } from "./mvp.ts";
import { OMA_FX } from "./oma.ts";
import { OPAL_FX } from "./opal.ts";
import { SUDO_FX } from "./sudo.ts";
import { VOLTY_FX } from "./volty.ts";

export const FIGURE_FX: Readonly<Record<FigureFxId, FigureFxProfile>> = {
  sudo: SUDO_FX,
  hush: HUSH_FX,
  lux: LUX_FX,
  magpie: MAGPIE_FX,
  volty: VOLTY_FX,
  halo: HALO_FX,
  afk: AFK_FX,
  oma: OMA_FX,
  opal: OPAL_FX,
  mvp: MVP_FX,
};

/** Maps each figure burst motif to its numeric SDF code in `vfxShaders.ts` (Shape.FigureBurst). */
export const BURST_CODE: Readonly<Record<BurstKind, number>> = {
  spinner: 0,
  slab: 1,
  ringFlash: 2,
  sawtooth: 3,
  zigzag: 4,
  wave: 5,
  reticle: 6,
  caliper: 7,
  ovalPrism: 8,
  gear: 9,
};

/** Returns the Operative's visual profile, or null for unknown/non-figure ids. */
export function figureFxOf(id: string | null | undefined): FigureFxProfile | null {
  if (!id) return null;
  return (FIGURE_FX as Record<string, FigureFxProfile | undefined>)[id] ?? null;
}

/** Normalizes a Program's CastShape kind & aim into the six distinct cast gesture kinds. */
export function castKindOf(shape: string, aim: string): CastKind {
  switch (shape) {
    case "line":
      return "line";
    case "cone":
      return "cone";
    case "circle":
      return "circle";
    case "target":
      return "target";
    case "move":
      return "move";
    case "nova":
    case "self":
      return "self";
    default:
      if (aim === "enemy" || aim === "ally") return "target";
      return aim === "point" ? "circle" : "self";
  }
}
