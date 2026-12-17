// LUX on the hero shader: pearl white and champagne gold over black, read from 55 pixels up.
// Her white bolero and boots carry the silhouette on the dark lane; the black top, shorts and tights need lift and
// a crisp rim to stay apart from the road; lacquered props (Applicator, PIP) and the gold keep a tight highlight.
import type { HeroPartStyle, HeroRenderConfig } from "../heroRenderConfig.ts";

const WARM_INK = "#3a1f1c";
const COOL_INK = "#10111c";

const FACE: HeroPartStyle = {
  rampRow: 0,
  isFace: true,
  isSkin: true,
  specStrength: 0.0,
  specPower: 16,
  metalness: 0.0,
  envReflect: 0.0,
  rimStrength: 0.30,
  // The face patch lies inside the head's skin, which carries the jaw line.
  outlineWidth: 0.0,
  matchOutlineWidth: 0.0,
  outlineTint: WARM_INK,
  outlineTintMix: 0.45,
};

const HEAD_SKIN: HeroPartStyle = { ...FACE, isFace: false, rimStrength: 0.34, outlineWidth: 0.64, matchOutlineWidth: 0.48, outlineTintMix: 0.42 };

const BODY_SKIN: HeroPartStyle = {
  rampRow: 1,
  isSkin: true,
  // A trace of sheen: the sheet gives her gold highlight lines along collarbones and cheekbones.
  specStrength: 0.05,
  specPower: 24,
  metalness: 0.0,
  envReflect: 0.0,
  rimStrength: 0.44,
  outlineWidth: 0.66,
  matchOutlineWidth: 0.50,
  outlineTint: WARM_INK,
  outlineTintMix: 0.42,
};

// Slim fingers clump into a dark blot at match size under a full-width line.
const HAND: HeroPartStyle = { ...BODY_SKIN, outlineWidth: 0.46, matchOutlineWidth: 0.34 };

const HAIR: HeroPartStyle = {
  rampRow: 2,
  isHair: true,
  specStrength: 0.0,
  specPower: 32,
  metalness: 0.0,
  envReflect: 0.10,
  // Black hair on a dark road lives from its rim and its specular band.
  rimStrength: 1.10,
  outlineWidth: 0.72,
  matchOutlineWidth: 0.56,
  outlineTint: "#0c0d18",
  outlineTintMix: 0.30,
  outerSilhouetteOnly: true,
  emissiveScale: 1.7,
  matchLift: 0.16,
};

const BOLERO: HeroPartStyle = {
  rampRow: 4,
  // Pearl: a soft broad sheen, never chalk.
  specStrength: 0.16,
  specPower: 26,
  metalness: 0.0,
  envReflect: 0.06,
  rimStrength: 0.52,
  outlineWidth: 0.76,
  matchOutlineWidth: 0.60,
  outlineTint: "#2a2c40",
  outlineTintMix: 0.30,
  emissiveScale: 1.5,
  matchLift: 0.06,
};

const CLOTH_DARK: HeroPartStyle = {
  rampRow: 3,
  specStrength: 0.06,
  specPower: 20,
  metalness: 0.0,
  envReflect: 0.04,
  rimStrength: 1.0,
  outlineWidth: 0.80,
  matchOutlineWidth: 0.66,
  outlineTint: COOL_INK,
  outlineTintMix: 0.18,
  matchLift: 0.11,
};

const BOOT: HeroPartStyle = {
  rampRow: 4,
  // Armoured and lacquered, with gold blade heels painted into the same texture.
  specStrength: 0.38,
  specPower: 48,
  metalness: 0.08,
  envReflect: 0.16,
  rimStrength: 0.70,
  outlineWidth: 0.78,
  matchOutlineWidth: 0.62,
  outlineTint: "#262a42",
  outlineTintMix: 0.26,
  matchLift: 0.05,
};

const LACQUER: HeroPartStyle = {
  rampRow: 5,
  specStrength: 0.66,
  specPower: 76,
  metalness: 0.28,
  envReflect: 0.36,
  rimStrength: 1.05,
  outlineWidth: 0.64,
  matchOutlineWidth: 0.46,
  outlineTint: COOL_INK,
  outlineTintMix: 0.20,
  emissiveScale: 1.7,
};

const GOLD: HeroPartStyle = {
  rampRow: 6,
  specStrength: 0.78,
  specPower: 88,
  metalness: 0.72,
  envReflect: 0.46,
  rimStrength: 0.90,
  outlineWidth: 0.60,
  matchOutlineWidth: 0.44,
  outlineTint: "#3a2a12",
  outlineTintMix: 0.30,
};

export const LUX_HERO_RENDER: HeroRenderConfig = {
  id: "lux",
  maps: { ramp: "ramp", faceData: "face_data", hairShift: "hair_shift" },
  faceAtlasMode: "quad2x2",
  preferStage3d: false,
  stageRimPx: 1.55,
  matchRimPx: 1.5,
  // Champagne gold: the ring light and the gold piping bounce warm onto bolero and hair.
  accentBounceColor: "#ffd9a0",
  parts: [
    { match: /lux_face\b/i, style: FACE },
    { match: /lux_head_skin/i, style: HEAD_SKIN },
    { match: /lux_hand/i, style: HAND },
    { match: /lux_body_skin|lux_skin/i, style: BODY_SKIN },
    { match: /lux_hair|\bhair\b/i, style: HAIR },
    { match: /lux_bolero/i, style: BOLERO },
    { match: /lux_boot|\bboot_[lr]\b/i, style: BOOT },
    { match: /lux_compact|\bcompact\b|lux_gold/i, style: GOLD },
    { match: /lux_pip|\bpip\b|lux_applicator|\bapplicator\b/i, style: LACQUER },
    { match: /lux_cloth_dark/i, style: CLOTH_DARK },
  ],
  defaultPart: CLOTH_DARK,
};
