// HALO on the hero shader: stage white, cobalt and silver. Rows of his ramp map are baked by
// the model pipeline; the figure uses row 4 (cool cobalt-lilac shadow), the microphone row 6.
import type { HeroPartStyle, HeroRenderConfig } from "../heroRenderConfig.ts";

/** Ink on white cloth and pale hair: a deep cobalt instead of black, as the illustration draws its lines. */
const COBALT_INK = "#141c52";

// His figure is one mesh with one material, as Meshy delivers it: skin, hair, jacket and white cloth share this style.
const FIGURE: HeroPartStyle = {
  rampRow: 4,
  // Stage satin and polished boots: a soft highlight that white cloth still carries.
  specStrength: 0.14,
  specPower: 28,
  metalness: 0.0,
  envReflect: 0.06,
  rimStrength: 0.8,
  outlineWidth: 0.78,
  matchOutlineWidth: 0.64,
  outlineTint: COBALT_INK,
  outlineTintMix: 0.24,
  // The collar's piping is his team light and the largest lit shape seen from above.
  emissiveScale: 1.5,
  matchLift: 0.16,
};

const MIC: HeroPartStyle = {
  rampRow: 6,
  specStrength: 0.74,
  specPower: 84,
  metalness: 0.5,
  envReflect: 0.42,
  rimStrength: 1.15,
  // Thin enough that the mic stays a mic at 55 pixels.
  outlineWidth: 0.66,
  matchOutlineWidth: 0.46,
  outlineTint: "#0e1230",
  outlineTintMix: 0.16,
};

export const HALO_HERO_RENDER: HeroRenderConfig = {
  id: "halo",
  maps: { ramp: "ramp" },
  preferStage3d: false,
  stageRimPx: 1.5,
  matchRimPx: 1.4,
  accentBounceColor: "#3f6bff",
  parts: [{ match: /halo_mic/i, style: MIC }],
  defaultPart: FIGURE,
};
