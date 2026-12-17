// Opt-in table for flagship anime hero rendering (`visual-bar.md`).
// Any Operative opts in by adding its maps under `art/models/operatives/<id>/maps/`, its styles in its own
// `<id>Fx/heroRender.ts` and one table entry here.
// Figures not listed here keep the existing shader path unchanged.

import { AFK_HERO_RENDER } from "./afkFx/heroRender.ts";
import { HALO_HERO_RENDER } from "./haloFx/heroRender.ts";
import { HUSH_HERO_RENDER } from "./hushFx/heroRender.ts";
import { LUX_HERO_RENDER } from "./luxFx/heroRender.ts";
import { MAGPIE_HERO_RENDER } from "./magpieFx/heroRender.ts";
import { MVP_HERO_RENDER } from "./mvpFx/heroRender.ts";
import { OPAL_HERO_RENDER } from "./opalFx/heroRender.ts";

export type HeroRampRow =
  | 0 // face
  | 1 // body skin
  | 2 // hair
  | 3 // matte dark cloth
  | 4 // light cloth (white top / socks)
  | 5 // satin / glossy prop (headset, tail, tablet, sneakers)
  | 6 // metal / emitter
  | 7; // warm accent

export interface HeroPartStyle {
  /** Which row of the figure's 8-row ramp texture (0..7) shades this material. */
  rampRow: HeroRampRow;
  /** Semantic flags for special anime shading paths. */
  isFace?: boolean;
  isSkin?: boolean;
  isHair?: boolean;
  /** Material-true specular response (0 = velvet matte cloth, 0.6+ = glossy plastic/lacquer/metal). */
  specStrength: number;
  /** Blinn/GGX specular exponent (higher = tighter, glossier highlight). */
  specPower: number;
  /** Metallic reflection factor (0 = dielectric, 1 = brushed metal). */
  metalness: number;
  /** Twilight sky / stage reflection tint strength on glossy and metallic parts. */
  envReflect: number;
  /** Rim light multiplier for this part (lower on face/skin, crisper on dark cloth/hair/props). */
  rimStrength: number;
  /** Outline pixel width multiplier relative to the base width (0 = disabled, e.g. face oval). */
  outlineWidth: number;
  /** Match-camera outline multiplier so thin white bands and small faces stay crisp at 55-80 px. */
  matchOutlineWidth: number;
  /** Preferred tinted ink colour (hex) blended with darkened base colour. */
  outlineTint: string;
  /** How much darkened base colour mixes into outlineTint (0..1). */
  outlineTintMix: number;
  /** Filter outline geometry to outer silhouette faces only (prevents interior black lines inside hair!). */
  outerSilhouetteOnly?: boolean;
  /** Emissive intensity multiplier on LED-masked texels for this part. */
  emissiveScale?: number;
  /** Extra lift in match view for dark streetwear separation over dark wet asphalt. */
  matchLift?: number;
}

export interface HeroPartRule {
  /** Case-insensitive regex matching `${meshName} ${matName}`. */
  match: RegExp;
  style: HeroPartStyle;
}

export interface HeroRenderConfig {
  id: string;
  /** Map file stems resolved under `art/models/operatives/<id>/maps/`. */
  maps: {
    ramp: string;
    faceData?: string;
    hairShift?: string;
  };
  /** Whether the live 3D close stage replaces static stage paintings by default for this figure. */
  preferStage3d: boolean;
  /** Face expression atlas layout: legacy 2x2 pre-scaled UVs (`quad2x2`) or normalized [0..1]^2 UVs on a 3x2 6-expression sheet (`grid3x2`). */
  faceAtlasMode?: "quad2x2" | "grid3x2";
  /** Screen-space depth-offset rim width (pixels at 1x DPR) on close stage and in match. */
  stageRimPx: number;
  matchRimPx: number;
  /** Signature emissive bounce tint (e.g. SUDO's rose-magenta tail spinner bounce onto sleeve/hair). */
  accentBounceColor: string;
  /** Ordered per-material rules; first match wins. */
  parts: readonly HeroPartRule[];
  defaultPart: HeroPartStyle;
}

const SUDO_FACE: HeroPartStyle = {
  rampRow: 0,
  isFace: true,
  isSkin: true,
  specStrength: 0.0,
  specPower: 16,
  metalness: 0.0,
  envReflect: 0.0,
  rimStrength: 0.34,
  outlineWidth: 0.0, // face oval is an open inner patch; head skin carries the delicate jawline outline
  matchOutlineWidth: 0.0,
  outlineTint: "#5a2f2b",
  outlineTintMix: 0.45,
};

const SUDO_HEAD_SKIN: HeroPartStyle = {
  rampRow: 0,
  isSkin: true,
  specStrength: 0.0,
  specPower: 16,
  metalness: 0.0,
  envReflect: 0.0,
  rimStrength: 0.36,
  outlineWidth: 0.64,
  matchOutlineWidth: 0.48,
  outlineTint: "#4a2729",
  outlineTintMix: 0.42,
};

const SUDO_SKIN: HeroPartStyle = {
  rampRow: 1,
  isSkin: true,
  specStrength: 0.03,
  specPower: 20,
  metalness: 0.0,
  envReflect: 0.0,
  rimStrength: 0.40,
  outlineWidth: 0.66,
  matchOutlineWidth: 0.50,
  outlineTint: "#4e2a2c",
  outlineTintMix: 0.42,
};

const SUDO_HAIR: HeroPartStyle = {
  rampRow: 2,
  isHair: true,
  specStrength: 0.0, // handled by dedicated double-tier anisotropic angel-ring hair specular
  specPower: 32,
  metalness: 0.0,
  envReflect: 0.08,
  rimStrength: 0.84,
  outlineWidth: 0.72,
  matchOutlineWidth: 0.56,
  outlineTint: "#4e2112",
  outlineTintMix: 0.46,
  outerSilhouetteOnly: true, // zero interior black lines inside hair bangs!
  matchLift: 0.14,
};

const SUDO_CLOTH_DARK: HeroPartStyle = {
  rampRow: 3,
  specStrength: 0.04, // rich velvet-matte charcoal streetwear
  specPower: 18,
  metalness: 0.0,
  envReflect: 0.04,
  rimStrength: 0.96,
  outlineWidth: 0.80,
  matchOutlineWidth: 0.68,
  outlineTint: "#121320",
  outlineTintMix: 0.18,
  matchLift: 0.095,
};

const SUDO_CLOTH_LIGHT: HeroPartStyle = {
  rampRow: 4,
  specStrength: 0.05,
  specPower: 20,
  metalness: 0.0,
  envReflect: 0.03,
  rimStrength: 0.56,
  outlineWidth: 0.76,
  matchOutlineWidth: 0.60,
  outlineTint: "#282e46",
  outlineTintMix: 0.30,
  matchLift: 0.11,
};

const SUDO_HEADSET: HeroPartStyle = {
  rampRow: 5,
  specStrength: 0.64,
  specPower: 72,
  metalness: 0.26,
  envReflect: 0.34,
  rimStrength: 1.05,
  outlineWidth: 0.76,
  matchOutlineWidth: 0.58,
  outlineTint: "#141626",
  outlineTintMix: 0.20,
  emissiveScale: 1.62,
};

const SUDO_TAIL: HeroPartStyle = {
  rampRow: 5,
  specStrength: 0.62,
  specPower: 68,
  metalness: 0.22,
  envReflect: 0.30,
  rimStrength: 1.08,
  outlineWidth: 0.72,
  matchOutlineWidth: 0.44, // keeps crisp white tail bands legible at 55-80 px
  outlineTint: "#18182a",
  outlineTintMix: 0.22,
  emissiveScale: 1.48,
};

const SUDO_SPINNER: HeroPartStyle = {
  rampRow: 6,
  specStrength: 0.74,
  specPower: 84,
  metalness: 0.45,
  envReflect: 0.42,
  rimStrength: 1.15,
  outlineWidth: 0.72,
  matchOutlineWidth: 0.46,
  outlineTint: "#121424",
  outlineTintMix: 0.16,
  emissiveScale: 1.72,
};

const SUDO_SNEAKER: HeroPartStyle = {
  rampRow: 5,
  specStrength: 0.32,
  specPower: 42,
  metalness: 0.05,
  envReflect: 0.14,
  rimStrength: 0.88,
  outlineWidth: 0.78,
  matchOutlineWidth: 0.62,
  outlineTint: "#181a2c",
  outlineTintMix: 0.24,
};

const SUDO_TABLET: HeroPartStyle = {
  rampRow: 5,
  specStrength: 0.56,
  specPower: 64,
  metalness: 0.25,
  envReflect: 0.32,
  rimStrength: 0.92,
  outlineWidth: 0.68,
  matchOutlineWidth: 0.54,
  outlineTint: "#141828",
  outlineTintMix: 0.20,
};

const SUDO_LANYARD: HeroPartStyle = {
  rampRow: 6,
  specStrength: 0.44,
  specPower: 52,
  metalness: 0.35,
  envReflect: 0.26,
  rimStrength: 0.70,
  outlineWidth: 0.56,
  matchOutlineWidth: 0.44,
  outlineTint: "#1a1c2e",
  outlineTintMix: 0.25,
};

export const HERO_RENDER_CONFIGS: Partial<Record<string, HeroRenderConfig>> = {
  afk: AFK_HERO_RENDER,
  halo: HALO_HERO_RENDER,
  hush: HUSH_HERO_RENDER,
  lux: LUX_HERO_RENDER,
  magpie: MAGPIE_HERO_RENDER,
  mvp: MVP_HERO_RENDER,
  opal: OPAL_HERO_RENDER,
  sudo: {
    id: "sudo",
    maps: {
      ramp: "ramp",
      faceData: "face_data",
      hairShift: "hair_shift",
    },
    faceAtlasMode: "grid3x2",
    preferStage3d: false,
    stageRimPx: 1.55,
    matchRimPx: 1.45,
    accentBounceColor: "#ff55c8",
    parts: [
      { match: /sudo_face|\bface\b/i, style: SUDO_FACE },
      { match: /sudo_hand_skin/i, style: SUDO_HEAD_SKIN }, // SUDO's head + neck skin primitive
      { match: /sudo_body|sudo_hand|\bhand\b/i, style: SUDO_SKIN },
      { match: /sudo_hair|\bhair\b/i, style: SUDO_HAIR },
      { match: /sudo_headset|\bheadset\b/i, style: SUDO_HEADSET },
      { match: /sudo_spinner|\bspinner\b/i, style: SUDO_SPINNER },
      { match: /sudo_tail|\btail\b/i, style: SUDO_TAIL },
      { match: /sudo_croptop|sudo_stocking/i, style: SUDO_CLOTH_LIGHT },
      { match: /sudo_hoodie|sudo_skirt|sudo_shorts/i, style: SUDO_CLOTH_DARK },
      { match: /sudo_sneaker|\bsneaker\b/i, style: SUDO_SNEAKER },
      { match: /sudo_tablet|\btablet\b|holster/i, style: SUDO_TABLET },
      { match: /sudo_lanyard|\blanyard\b/i, style: SUDO_LANYARD },
    ],
    defaultPart: SUDO_CLOTH_DARK,
  },
};

export function heroRenderConfigFor(id: string): HeroRenderConfig | null {
  return HERO_RENDER_CONFIGS[id] ?? null;
}

export function resolveHeroPartStyle(config: HeroRenderConfig, meshName: string, matName: string): HeroPartStyle {
  const tag = `${meshName} ${matName}`;
  for (const rule of config.parts) {
    if (rule.match.test(tag)) return rule.style;
  }
  return config.defaultPart;
}
