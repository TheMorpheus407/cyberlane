// OPAL on the hero shader: porcelain, lacquer and opal. Rows of her ramp map are baked by
// the model pipeline (0 face, 1 arms, 2 crest, 3 tunic, 4 trousers, 5 gloves and boots,
// 6 crystal and metal, 7 collar opal).
import type { HeroPartStyle, HeroRenderConfig } from "../heroRenderConfig.ts";

/** Ink on porcelain: a dark violet instead of black, so the pale head keeps a clean edge without a hard ring. */
const PORCELAIN_INK = "#2a2648";
/** Ink on lilac lacquer and pearl cloth. */
const LILAC_INK = "#14102a";

const FACE: HeroPartStyle = {
  rampRow: 0,
  isFace: true,
  isSkin: true,
  specStrength: 0.0,
  specPower: 16,
  metalness: 0.0,
  envReflect: 0.0,
  rimStrength: 0.30,
  outlineWidth: 0.0,
  matchOutlineWidth: 0.0,
  outlineTint: PORCELAIN_INK,
  outlineTintMix: 0.4,
};

const PORCELAIN: HeroPartStyle = {
  rampRow: 1,
  isSkin: true,
  // Glazed, not skin: a small tight highlight on skull and shoulder balls.
  specStrength: 0.22,
  specPower: 56,
  metalness: 0.0,
  envReflect: 0.10,
  rimStrength: 0.62,
  outlineWidth: 0.70,
  matchOutlineWidth: 0.74,
  outlineTint: PORCELAIN_INK,
  outlineTintMix: 0.36,
};

const CREST: HeroPartStyle = {
  rampRow: 2,
  specStrength: 0.72,
  specPower: 90,
  metalness: 0.30,
  envReflect: 0.46,
  rimStrength: 1.2,
  outlineWidth: 0.62,
  matchOutlineWidth: 0.5,
  outlineTint: "#3a3c78",
  outlineTintMix: 0.3,
  // Thin plates standing close together: ink only on the fan's outer edge, none between the plates.
  outerSilhouetteOnly: true,
  matchLift: 0.10,
};

const TUNIC: HeroPartStyle = {
  rampRow: 3,
  specStrength: 0.50,
  specPower: 60,
  metalness: 0.06,
  envReflect: 0.22,
  rimStrength: 0.92,
  outlineWidth: 0.80,
  matchOutlineWidth: 0.92,
  outlineTint: LILAC_INK,
  outlineTintMix: 0.12,
  emissiveScale: 1.5,
};

const TROUSERS: HeroPartStyle = {
  rampRow: 4,
  specStrength: 0.10,
  specPower: 24,
  metalness: 0.0,
  envReflect: 0.05,
  rimStrength: 0.60,
  outlineWidth: 0.80,
  matchOutlineWidth: 0.92,
  outlineTint: LILAC_INK,
  outlineTintMix: 0.14,
};

const GLOSS: HeroPartStyle = {
  rampRow: 5,
  specStrength: 0.58,
  specPower: 70,
  metalness: 0.08,
  envReflect: 0.26,
  rimStrength: 1.0,
  outlineWidth: 0.76,
  matchOutlineWidth: 0.86,
  outlineTint: LILAC_INK,
  outlineTintMix: 0.12,
};

const ATOMISER: HeroPartStyle = {
  rampRow: 6,
  specStrength: 0.80,
  specPower: 96,
  metalness: 0.40,
  envReflect: 0.50,
  rimStrength: 1.2,
  outlineWidth: 0.70,
  matchOutlineWidth: 0.72,
  outlineTint: "#30346a",
  outlineTintMix: 0.12,
  emissiveScale: 1.4,
  matchLift: 0.12,
};

export const OPAL_HERO_RENDER: HeroRenderConfig = {
  id: "opal",
  maps: { ramp: "ramp" },
  preferStage3d: false,
  stageRimPx: 1.5,
  matchRimPx: 1.4,
  // The opal's pale lilac bounces onto collar and jaw.
  accentBounceColor: "#cdb6ff",
  parts: [
    { match: /opal_face/i, style: FACE },
    { match: /opal_head_hand/i, style: PORCELAIN },
    { match: /crest/i, style: CREST },
    { match: /atomiser/i, style: ATOMISER },
    { match: /tunic/i, style: TUNIC },
    { match: /opal_glove|boot/i, style: GLOSS },
    { match: /opal_body/i, style: TROUSERS },
  ],
  defaultPart: TROUSERS,
};
