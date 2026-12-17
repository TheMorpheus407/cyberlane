// MVP is porcelain, navy enamel and polished brass (`docs/characters/mvp.md`): hard glossy materials throughout.
// The figure Meshy delivers is one mesh with one material: ivory porcelain, navy enamel and brass in one lacquered
// surface. Only its rim is inked: a line around every plate of the tutu turns to noise at 55 to 80 px.
import type { HeroPartStyle, HeroRenderConfig } from "../heroRenderConfig.ts";

const MVP_ENAMEL: HeroPartStyle = {
  rampRow: 5,
  specStrength: 0.42,
  specPower: 56,
  metalness: 0.12,
  envReflect: 0.24,
  rimStrength: 1.0,
  outlineWidth: 0.72,
  matchOutlineWidth: 0.56,
  outlineTint: "#0c1230",
  outlineTintMix: 0.22,
  outerSilhouetteOnly: true,
  matchLift: 0.12,
  // The mainspring's window in her chest is her team light.
  emissiveScale: 1.7,
};

const MVP_BRASS: HeroPartStyle = {
  rampRow: 6,
  specStrength: 0.72,
  specPower: 76,
  metalness: 0.6,
  envReflect: 0.4,
  rimStrength: 1.1,
  outlineWidth: 0.72,
  matchOutlineWidth: 0.5,
  outlineTint: "#3a2408",
  outlineTintMix: 0.3,
  emissiveScale: 1.5,
};

export const MVP_HERO_RENDER: HeroRenderConfig = {
  id: "mvp",
  maps: { ramp: "ramp" },
  preferStage3d: false,
  stageRimPx: 1.55,
  matchRimPx: 1.45,
  // The mainspring behind her chest window lights brass and porcelain around it.
  accentBounceColor: "#ffd27a",
  parts: [
    { match: /mvp_key/i, style: MVP_BRASS },
    { match: /mvp_figure/i, style: MVP_ENAMEL },
  ],
  defaultPart: MVP_ENAMEL,
};
