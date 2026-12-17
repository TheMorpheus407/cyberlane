// MAGPIE on the hero shader: which ramp row, specular, rim and outline each of her parts takes
// (the model pipeline bakes the ramp's rows named here). Her figure is one Meshy 7 Ultra
// model in three nodes: DOLORES, the head with its cable dreadlocks,
// and the rest of her. The match camera sees her from above at 55 to 80 pixels: DOLORES carries the strongest
// rim and the team light in her seams, and every part keeps the roster's full ink.
import type { HeroPartStyle, HeroRenderConfig } from "../heroRenderConfig.ts";

const INK = "#1a0f14";

/** Tank top, boiler-suit trousers, belt, boots and her left arm are one surface: the warm cloth ramp serves all. */
const BODY: HeroPartStyle = {
  rampRow: 7,
  specStrength: 0.05,
  specPower: 18,
  metalness: 0,
  envReflect: 0.02,
  rimStrength: 0.9,
  outlineWidth: 0.84,
  matchOutlineWidth: 1.0,
  outlineTint: INK,
  outlineTintMix: 0.12,
  matchLift: 0.2,
};

/**
 * Face, neck, optic plate and the dreadlocks are one surface. It is shaded as rubber cable and skin without the
 * hair highlight band, so the dreads stay black and their bolt tips carry the light; inner lines between the
 * dreads are left out.
 */
const HEAD: HeroPartStyle = {
  rampRow: 1,
  specStrength: 0.12,
  specPower: 30,
  metalness: 0,
  envReflect: 0.06,
  rimStrength: 0.8,
  outlineWidth: 0.7,
  matchOutlineWidth: 0.8,
  outlineTint: "#140c12",
  outlineTintMix: 0.25,
  outerSilhouetteOnly: true,
  matchLift: 0.1,
};

const DOLORES: HeroPartStyle = {
  rampRow: 5,
  specStrength: 0.3,
  specPower: 46,
  metalness: 0.12,
  envReflect: 0.06,
  rimStrength: 1.2,
  outlineWidth: 0.9,
  matchOutlineWidth: 1.0,
  outlineTint: INK,
  outlineTintMix: 0.1,
  emissiveScale: 1.1,
  matchLift: 0.2,
};

export const MAGPIE_HERO_RENDER: HeroRenderConfig = {
  id: "magpie",
  maps: { ramp: "ramp" },
  preferStage3d: false,
  stageRimPx: 1.5,
  matchRimPx: 1.5,
  // The welding arc's rust orange bounces onto her from DOLORES.
  accentBounceColor: "#ff7a2e",
  parts: [
    { match: /dolores/i, style: DOLORES },
    { match: /magpie_head/i, style: HEAD },
  ],
  defaultPart: BODY,
};
