// AFK on the hero shader: which ramp row and which outline each of his materials gets
// (`art/models/operatives/afk/maps/ramp.png`, baked by the model pipeline).
// At the match camera he is a pale hood under a dark machine: the hoodie carries the light, the rig gets the lift
// and the rim so its arms read against the road, and the outlines stay thin on the small things he holds.
import type { HeroPartStyle, HeroRenderConfig } from "../heroRenderConfig.ts";

const INK = "#16141f";

const FACE: HeroPartStyle = {
  rampRow: 0,
  isFace: true,
  isSkin: true,
  specStrength: 0,
  specPower: 16,
  metalness: 0,
  envReflect: 0,
  rimStrength: 0.3,
  outlineWidth: 0,
  matchOutlineWidth: 0,
  outlineTint: "#3a2420",
  outlineTintMix: 0.4,
};

const SKIN: HeroPartStyle = {
  rampRow: 1,
  isSkin: true,
  specStrength: 0.03,
  specPower: 20,
  metalness: 0,
  envReflect: 0,
  rimStrength: 0.4,
  outlineWidth: 0.66,
  matchOutlineWidth: 0.5,
  outlineTint: "#35201e",
  outlineTintMix: 0.4,
  matchLift: 0.06,
};

const HAIR: HeroPartStyle = {
  rampRow: 2,
  isHair: true,
  specStrength: 0,
  specPower: 32,
  metalness: 0,
  envReflect: 0.06,
  rimStrength: 0.9,
  outlineWidth: 0.7,
  matchOutlineWidth: 0.5,
  outlineTint: "#14121e",
  outlineTintMix: 0.3,
  outerSilhouetteOnly: true,
  matchLift: 0.1,
};

// Hoodie, hood, shorts, leggings, socks and sneakers share one texture; the hoodie is most of what the camera sees.
const CLOTHES: HeroPartStyle = {
  rampRow: 4,
  specStrength: 0.04,
  specPower: 18,
  metalness: 0,
  envReflect: 0.03,
  // The delivered model is one material: the dark machine on his back shares this style and needs the rim and lift.
  rimStrength: 1.0,
  outlineWidth: 0.8,
  matchOutlineWidth: 0.6,
  outlineTint: INK,
  outlineTintMix: 0.22,
  matchLift: 0.1,
};

const CHEST_DISPLAY: HeroPartStyle = {
  rampRow: 5,
  specStrength: 0.4,
  specPower: 60,
  metalness: 0.1,
  envReflect: 0.2,
  rimStrength: 0.5,
  outlineWidth: 0,
  matchOutlineWidth: 0,
  outlineTint: INK,
  outlineTintMix: 0.2,
  emissiveScale: 1.7,
};

const RIG: HeroPartStyle = {
  rampRow: 6,
  specStrength: 0.6,
  specPower: 70,
  metalness: 0.4,
  envReflect: 0.36,
  rimStrength: 1.2,
  outlineWidth: 0.74,
  matchOutlineWidth: 0.52,
  outlineTint: "#120f18",
  outlineTintMix: 0.18,
  emissiveScale: 1.8,
  matchLift: 0.17,
};

const HELD: HeroPartStyle = {
  rampRow: 5,
  specStrength: 0.34,
  specPower: 44,
  metalness: 0.05,
  envReflect: 0.14,
  rimStrength: 0.8,
  outlineWidth: 0.62,
  matchOutlineWidth: 0.46,
  outlineTint: INK,
  outlineTintMix: 0.24,
  matchLift: 0.06,
};

export const AFK_HERO_RENDER: HeroRenderConfig = {
  id: "afk",
  maps: { ramp: "ramp" },
  preferStage3d: false,
  stageRimPx: 1.5,
  matchRimPx: 1.5,
  // the brick red of his rig's panels, bounced onto the hood
  accentBounceColor: "#ff6a4a",
  parts: [
    { match: /afk_face/i, style: FACE },
    { match: /afk_head_skin|afk_hand_skin/i, style: SKIN },
    { match: /afk_hair/i, style: HAIR },
    { match: /afk_chest_led/i, style: CHEST_DISPLAY },
    { match: /afk_arm_gun|afk_arm_screen|afk_backpack/i, style: RIG },
    { match: /afk_noodles|afk_phone/i, style: HELD },
    { match: /afk_body|afk_hood/i, style: CLOTHES },
  ],
  defaultPart: CLOTHES,
};
