// HUSH's entry of the hero-render table (`heroRenderConfig.ts`): one style per material of his match model.
import type { HeroPartStyle, HeroRenderConfig } from "../heroRenderConfig.ts";

// HUSH: oxblood, bone white and black on a dark lane. The black parts (trousers, forearms, respirator) carry a
// match lift and a strong rim so the wall keeps its outline at 55 px; the coat and the stole carry the colour.
const HUSH_SKIN: HeroPartStyle = {
  rampRow: 1,
  isSkin: true,
  specStrength: 0.05,
  specPower: 22,
  metalness: 0.0,
  envReflect: 0.0,
  rimStrength: 0.62,
  outlineWidth: 0.66,
  matchOutlineWidth: 0.50,
  outlineTint: "#2a1416",
  outlineTintMix: 0.40,
  matchLift: 0.06,
};

const HUSH_COAT: HeroPartStyle = {
  rampRow: 7,
  specStrength: 0.04,
  specPower: 18,
  metalness: 0.0,
  envReflect: 0.03,
  rimStrength: 0.92,
  outlineWidth: 0.84,
  matchOutlineWidth: 0.70,
  outlineTint: "#1c0a10",
  outlineTintMix: 0.26,
  matchLift: 0.10,
};

const HUSH_STOLE: HeroPartStyle = {
  rampRow: 4,
  specStrength: 0.05,
  specPower: 20,
  metalness: 0.0,
  envReflect: 0.03,
  rimStrength: 0.50,
  outlineWidth: 0.74,
  matchOutlineWidth: 0.52, // the flame pictograms stay legible beside a thin edge
  outlineTint: "#3a1820",
  outlineTintMix: 0.30,
  matchLift: 0.06,
};

const HUSH_CLOTH_DARK: HeroPartStyle = {
  rampRow: 3,
  specStrength: 0.04,
  specPower: 18,
  metalness: 0.0,
  envReflect: 0.04,
  rimStrength: 1.05,
  outlineWidth: 0.84,
  matchOutlineWidth: 0.70,
  outlineTint: "#0e0f1a",
  outlineTintMix: 0.16,
  matchLift: 0.13,
};

const HUSH_BOOT: HeroPartStyle = {
  rampRow: 5,
  specStrength: 0.30,
  specPower: 40,
  metalness: 0.08,
  envReflect: 0.14,
  rimStrength: 0.92,
  outlineWidth: 0.84,
  matchOutlineWidth: 0.66,
  outlineTint: "#10111c",
  outlineTintMix: 0.18,
  matchLift: 0.10,
};

const HUSH_FOREARM: HeroPartStyle = {
  rampRow: 6,
  specStrength: 0.70,
  specPower: 64,
  metalness: 0.55,
  envReflect: 0.40,
  rimStrength: 1.18,
  outlineWidth: 0.86,
  matchOutlineWidth: 0.68,
  outlineTint: "#0c0d18",
  outlineTintMix: 0.14,
  emissiveScale: 1.70,
  matchLift: 0.12,
};

const HUSH_RESPIRATOR: HeroPartStyle = {
  rampRow: 6,
  specStrength: 0.62,
  specPower: 72,
  metalness: 0.50,
  envReflect: 0.36,
  rimStrength: 1.10,
  outlineWidth: 0.70,
  matchOutlineWidth: 0.44, // keeps the five lights of the lens bar open at 55-80 px
  outlineTint: "#0c0d18",
  outlineTintMix: 0.14,
  emissiveScale: 1.85,
  matchLift: 0.08,
};

const HUSH_PLATE: HeroPartStyle = {
  rampRow: 5,
  specStrength: 0.46,
  specPower: 56,
  metalness: 0.20,
  envReflect: 0.24,
  rimStrength: 0.70,
  outlineWidth: 0.60,
  matchOutlineWidth: 0.44,
  outlineTint: "#3a2a26",
  outlineTintMix: 0.30,
};

export const HUSH_HERO_RENDER: HeroRenderConfig = {
  id: "hush",
  maps: { ramp: "ramp" },
  preferStage3d: false,
  stageRimPx: 1.55,
  matchRimPx: 1.60,
  // Candle light: what his emitter and lens bar throw back onto coat and stole.
  accentBounceColor: "#ffdcae",
  parts: [
    { match: /hush_skin/i, style: HUSH_SKIN },
    { match: /hush_coat/i, style: HUSH_COAT },
    { match: /hush_stole|hush_cranes/i, style: HUSH_STOLE },
    { match: /hush_boot/i, style: HUSH_BOOT },
    { match: /hush_forearm/i, style: HUSH_FOREARM },
    { match: /hush_respirator/i, style: HUSH_RESPIRATOR },
    { match: /hush_plate/i, style: HUSH_PLATE },
  ],
  defaultPart: HUSH_CLOTH_DARK,
};
