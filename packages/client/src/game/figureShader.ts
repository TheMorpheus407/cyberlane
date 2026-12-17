// Shipped-game stylised character shader for Operative figures (both hero close stage and live match).
// Keeps world/unit toon.ts untouched while giving figures:
//   - Tangent-space normal map relief (cotangent frame via dFdx/dFdy, works cleanly with skinning)
//   - Controlled anime face & skin ramp with warm peach-rose subsurface terminator (never muddy grey)
//   - Anisotropic Kajiya-Kay double-tier "angel ring" specular halo on hair
//   - Material-specific response (skin, hair, matte cloth + cavity AO, glossy plastic, brushed metal, team LED)
//   - Live 2x2 facial expression atlas UV offset (`uExprOffset`) for zero-cost expression switching & blinking
//   - Variable-width coloured anime ink outline (Guilty Gear / Genshin tinted dark-base ink, thin on face/hands)
import * as THREE from "three";
import { FX_LIGHT_SURFACE_GLSL, fxLightUniforms } from "./fxLights.ts";
import { matchFigureLighting, type FigureLightingUniforms } from "./figureLighting.ts";
import { DUMMY_DEPTH_TEX, FALLBACK_RAMP_TEX, NEUTRAL_FACE_DATA_TEX, NEUTRAL_HAIR_SHIFT_TEX } from "./heroMaps.ts";
import type { HeroPartStyle } from "./heroRenderConfig.ts";
import { ACTOR_RIM_GLSL, actorRimDefines, actorRimUniforms } from "./render/actorRim.ts";
import { toonLight } from "./toon.ts";
import { EMISSIVE_GAIN, materialUniforms } from "./world/materialLayer.ts";
import { CEL_SHADOW_GLSL, celShadowUniforms } from "./render/celShadow.ts";

export type FigureMaterialKind = "body" | "face" | "skin" | "hair" | "prop";

/** Canonical 2x2 face expression slots inside a figure's dedicated face atlas (top-left = default). */
export type FaceExpression = "smirk" | "focus" | "happy" | "startled";

/** Full 6-slot hero face expressions for high-craft 3x2 face atlases (neutral, grin, blink, hit, effort, happy). */
export type HeroFaceExpression = "grin" | "neutral" | "effort" | "blink" | "hit" | "happy";

export const FACE_EXPR_UV_OFFSET: Record<FaceExpression, readonly [number, number]> = {
  // glTF textures load with flipY=false (v=0 is top of PNG, v=1 is bottom).
  smirk: [0.0, 0.0],
  focus: [0.5, 0.0],
  happy: [0.0, 0.5],
  startled: [0.5, 0.5],
};

/** Maps either legacy 4-slot or flagship 6-slot expression names onto (scale, offset, eyesOpen) for the active atlas mode. */
export function resolveHeroFaceSlot(
  expr: HeroFaceExpression | FaceExpression,
  mode: "quad2x2" | "grid3x2" = "quad2x2",
): { scale: readonly [number, number]; offset: readonly [number, number]; eyesOpen: boolean } {
  if (mode === "grid3x2") {
    const sx = 1 / 3;
    const sy = 0.5;
    switch (expr) {
      case "grin":
      case "smirk":
        return { scale: [sx, sy], offset: [0.0, 0.0], eyesOpen: true };
      case "neutral":
        return { scale: [sx, sy], offset: [sx, 0.0], eyesOpen: true };
      case "effort":
      case "focus":
        return { scale: [sx, sy], offset: [sx * 2, 0.0], eyesOpen: true };
      case "blink":
        return { scale: [sx, sy], offset: [0.0, 0.5], eyesOpen: false };
      case "hit":
      case "startled":
        return { scale: [sx, sy], offset: [sx, 0.5], eyesOpen: true };
      case "happy":
        return { scale: [sx, sy], offset: [sx * 2, 0.5], eyesOpen: false };
    }
  }
  const legacy: FaceExpression =
    expr === "grin" || expr === "neutral" ? "smirk"
      : expr === "effort" ? "focus"
        : expr === "blink" ? "happy"
          : expr === "hit" ? "startled"
            : expr;
  return {
    scale: [1.0, 1.0],
    offset: FACE_EXPR_UV_OFFSET[legacy],
    eyesOpen: legacy !== "happy",
  };
}

export const NEUTRAL_NORMAL_TEX = (() => {
  const t = new THREE.DataTexture(new Uint8Array([128, 128, 255, 255]), 1, 1);
  t.colorSpace = THREE.NoColorSpace;
  t.needsUpdate = true;
  return t;
})();

export const NEUTRAL_ORM_TEX = (() => {
  // R = AO (1.0), G = Roughness (0.84), B = Metalness (0.0)
  const t = new THREE.DataTexture(new Uint8Array([255, 214, 0, 255]), 1, 1);
  t.colorSpace = THREE.NoColorSpace;
  t.needsUpdate = true;
  return t;
})();

export const ZERO_LED_TEX = (() => {
  const t = new THREE.DataTexture(new Uint8Array([0, 0, 0, 255]), 1, 1);
  t.colorSpace = THREE.NoColorSpace;
  t.needsUpdate = true;
  return t;
})();

/** Infer material kind from mesh/material name so sub-meshes automatically receive tailored shading. */
export function inferMaterialKind(meshName: string, matName: string, isBody: boolean): FigureMaterialKind {
  const tag = `${meshName} ${matName}`.toLowerCase();
  if (tag.includes("face")) return "face";
  if (tag.includes("hair")) return "hair";
  if (tag.includes("hand")) return "skin";
  if (isBody) return "body";
  return "prop";
}

function matKindCode(kind: FigureMaterialKind): number {
  switch (kind) {
    case "face":
    case "skin":
      return 1.0;
    case "hair":
      return 2.0;
    case "prop":
      return 3.0;
    default:
      return 0.0;
  }
}

const FIGURE_VERT = /* glsl */ `
#include <common>
#include <skinning_pars_vertex>
attribute vec3 toonNormal;
varying vec2 vUv;
varying vec3 vToonNormalW;
varying vec3 vSurfNormalW;
varying vec3 vWorldPos;
varying vec3 vLocalPos;
void main() {
  vUv = uv;
  vLocalPos = position;
  vec3 objectNormal = toonNormal;
  vec3 surfNormal = normal;
  #include <skinbase_vertex>
  #include <skinnormal_vertex>
  #ifdef USE_SKINNING
    surfNormal = vec4( skinMatrix * vec4( surfNormal, 0.0 ) ).xyz;
  #endif
  #include <begin_vertex>
  #include <skinning_vertex>
  vec4 wp = modelMatrix * vec4(transformed, 1.0);
  vWorldPos = wp.xyz;
  vToonNormalW = normalize(mat3(modelMatrix) * objectNormal);
  vSurfNormalW = normalize(mat3(modelMatrix) * surfNormal);
  gl_Position = projectionMatrix * viewMatrix * wp;
}`;

const FIGURE_FRAG = /* glsl */ `
uniform sampler2D baseMap;
uniform sampler2D ledMap;
uniform sampler2D ormMap;
uniform sampler2D normalMap;
uniform float hasNormalMap;
uniform float matKind;      // 0=body(auto), 1=skin/face, 2=hair, 3=hard-surface prop
uniform float stageMode;    // 1.0 = hero close stage lighting, 0.0 = match world lighting
uniform vec2 exprOffset;    // UV offset for 2x2 face expression atlas (non-zero only on face slot)
uniform vec3 teamColor;
uniform float ledCore;
uniform float laneRim;
uniform float ledPower;
uniform float materialLayer;
uniform float hitFlash;
uniform float dim;
uniform float faceY;
uniform vec3 keyDir;
uniform vec3 keyColor;
${CEL_SHADOW_GLSL}

varying vec2 vUv;
varying vec3 vToonNormalW;
varying vec3 vSurfNormalW;
varying vec3 vWorldPos;
varying vec3 vLocalPos;
${FX_LIGHT_SURFACE_GLSL}
${ACTOR_RIM_GLSL}

// Screen-space derivative cotangent frame: perturbs world normal cleanly with zero extra tangent VBOs.
vec3 perturbNormal(vec3 N, vec3 pos, vec2 uv, vec3 mapN, float strength) {
  vec3 dp1 = dFdx(pos);
  vec3 dp2 = dFdy(pos);
  vec2 duv1 = dFdx(uv);
  vec2 duv2 = dFdy(uv);
  vec3 dp2perp = cross(dp2, N);
  vec3 dp1perp = cross(N, dp1);
  vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
  vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
  float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-8);
  mat3 TBN = mat3(T * invmax, B * invmax, N);
  vec3 tn = normalize(vec3(mapN.xy * strength, max(mapN.z, 0.15)));
  return normalize(TBN * tn);
}

void main() {
  ACTOR_DISTANCE_OUT
  vec2 uvSample = vUv + exprOffset;
  vec3 base = texture2D(baseMap, uvSample).rgb;
  float led = texture2D(ledMap, vUv).r;
  vec3 orm = texture2D(ormMap, vUv).rgb;
  float ao = mix(1.0, clamp(orm.r, 0.58, 1.0), 0.72);
  float rough = clamp(orm.g, 0.10, 1.0);
  float metal = clamp(orm.b, 0.0, 1.0);

  vec3 nToon = normalize(vToonNormalW) * (gl_FrontFacing ? 1.0 : -1.0);
  vec3 nSurf = normalize(vSurfNormalW) * (gl_FrontFacing ? 1.0 : -1.0);
  vec3 viewDir = normalize(cameraPosition - vWorldPos);

  // Material classification (explicit per sub-mesh, or smart automatic skin/hair/cloth split on body).
  float isSkin = 0.0;
  float isHair = 0.0;
  float isProp = 0.0;
  if (matKind > 2.5) {
    isProp = 1.0;
  } else if (matKind > 1.5) {
    isHair = 1.0;
  } else if (matKind > 0.5) {
    isSkin = 1.0;
  } else {
    // Auto-classify body zones cleanly in linear sRGB color space:
    float warmDiff = base.r - base.b;
    float hairCue = step(0.18, base.r) * step(0.14, warmDiff) * step(base.g, base.r * 0.92) * smoothstep(faceY - 0.14, faceY - 0.02, vLocalPos.y);
    float skinCue = (1.0 - hairCue) * step(0.32, base.r) * step(0.20, base.g) * step(0.14, base.b)
                  * smoothstep(0.02, 0.08, warmDiff) * (1.0 - smoothstep(0.24, 0.36, warmDiff))
                  * (1.0 - step(0.70, base.b)); // exclude crisp white socks & tank top
    isHair = hairCue;
    isSkin = skinCue * step(0.22, vLocalPos.y);
  }

  // Apply normal map relief on cloth, hair & props; keep skin smooth and luminous!
  if (hasNormalMap > 0.5 && isSkin < 0.5) {
    vec3 mapN = texture2D(normalMap, vUv).xyz * 2.0 - 1.0;
    float nStr = mix(0.85, 0.45, isHair) * mix(0.65, 1.0, stageMode);
    nSurf = perturbNormal(nSurf, vWorldPos, vUv, mapN, nStr);
  }

  vec3 lDir = normalize(keyDir);
  float ndlToon = dot(nToon, lDir);
  float ndlSurf = dot(nSurf, lDir);
  // Skin/face uses clean smooth ellipsoid toon normals; clothing & props blend crisp sculpted relief!
  float shadeNdl = mix(mix(ndlToon, ndlSurf, 0.52), ndlToon, isSkin);
  // Modulate terminator gently by baked Cavity AO so deep folds slip naturally into cel shadow.
  float shade = shadeNdl - (1.0 - ao) * mix(0.45, 0.14, isSkin);

  // Crisp graphic anime cel ramp (two clean disciplined shadow bands matching splash image & target concept image!)
  float fw = max(fwidth(shade) * 0.85, 0.010);
  float edge1 = mix(0.024, 0.052, isSkin);
  float th1 = mix(0.08, -0.02, isSkin);
  float th2 = -0.34;
  float lit = smoothstep(th1 - edge1 - fw, th1 + edge1 + fw, shade);
  // What stands between the figure and the key light cuts into the same first shadow step; skin keeps its own light.
  if (stageMode < 0.5) lit *= mix(celShadow(vWorldPos, nToon, lDir), 1.0, isSkin);
  float mid = smoothstep(th2 - 0.045 - fw, th2 + 0.045 + fw, shade);

  // Material-specific anime shadow colour palettes (inspired by splash image blue-hour palette!):
  //   Skin: warm peachy-rose shadow (never muddy grey!)
  //   Hair: rich warm burnt-apricot/coral shadow
  //   Cloth/Props: cool twilight blue-violet shadow matching cyberlane's skyline & splash image!
  vec3 clothMid = vec3(0.62, 0.65, 0.82);
  vec3 clothDeep = vec3(0.40, 0.44, 0.64);
  vec3 skinMid = vec3(0.88, 0.72, 0.69);
  vec3 skinDeep = vec3(0.72, 0.54, 0.56);
  vec3 hairMid = vec3(0.80, 0.55, 0.49);
  vec3 hairDeep = vec3(0.58, 0.36, 0.39);

  vec3 midTint = mix(clothMid, skinMid, isSkin);
  midTint = mix(midTint, hairMid, isHair);
  vec3 deepTint = mix(clothDeep, skinDeep, isSkin);
  deepTint = mix(deepTint, hairDeep, isHair);

  vec3 col = mix(base * deepTint, base * midTint, mid);
  col = mix(col, base * keyColor, lit);

  // Warm peach-rose subsurface scatter (SSS) band right along the skin shadow terminator!
  // Never call pow(x, 2.0) when x can be negative (GLSL ES 3.00 produces NaN on shadowed skin!).
  float dSss = (shade - th1) * 5.2;
  float sssBand = exp(-(dSss * dSss)) * isSkin;
  col += vec3(0.24, 0.08, 0.05) * sssBand * base;

  // Apply gentle fold Cavity AO darkening in recessed creases (keeps face clean & bright!).
  col *= mix(1.0, ao, mix(0.42, 0.14, isSkin));

  // Subtle camera-side fill on hero stage ONLY (gentle so crisp two-tone cel bands stay graphic & bold!).
  if (stageMode > 0.5) {
    float camDot = smoothstep(-0.05, 0.9, dot(nToon, viewDir));
    float fillAmt = mix(0.06, 0.16, isSkin);
    col = mix(col, base * vec3(0.96, 0.94, 0.96), camDot * (1.0 - lit) * fillAmt);
  } else {
    // Match camera upper-body & hair readability lift so charcoal streetwear separates cleanly from wet dark streets!
    float upperMask = smoothstep(0.55, 1.25, vLocalPos.y);
    float hairBoost = isHair * 0.12;
    col = col * (1.0 + hairBoost) + vec3(0.032, 0.036, 0.050) * upperMask * (1.0 - isSkin);
  }

  // Anisotropic Kajiya-Kay double-tier "angel ring" anime hair specular highlight!
  if (isHair > 0.5) {
    vec3 worldUp = vec3(0.0, 1.0, 0.0);
    vec3 hairBitangent = normalize(worldUp - nSurf * dot(worldUp, nSurf) + vec3(0.0, 1e-4, 0.0));
    vec3 halfRaw = lDir + viewDir;
    vec3 halfV = dot(halfRaw, halfRaw) > 1e-6 ? normalize(halfRaw) : nSurf;
    // Primary bright horizontal halo ring + secondary soft highlight band
    float shift1 = dot(hairBitangent, halfV) - 0.18;
    float shift2 = dot(hairBitangent, halfV) + 0.06;
    float ring1 = smoothstep(0.16, 0.05, abs(shift1)) * smoothstep(0.05, 0.45, dot(nSurf, viewDir));
    float ring2 = smoothstep(0.22, 0.08, abs(shift2)) * 0.42 * smoothstep(0.0, 0.4, dot(nSurf, viewDir));
    float hairMask = smoothstep(-0.25, 0.35, ndlToon);
    vec3 haloCol = mix(base + vec3(0.32, 0.24, 0.18), vec3(1.0, 0.93, 0.84), 0.58);
    col += haloCol * (ring1 * 0.48 + ring2 * 0.28) * hairMask * mix(0.65, 1.0, stageMode);
  }

  // Crisp stepped PBR specular & sky-sunset reflection on glossy plastic, sneakers & brushed metal!
  // Keep matte cloth (high roughness, non-prop) softly velvety with zero plasticky glare.
  // Always clamp pow() bases >= 1e-4 (GLSL ES 3.00 leaves pow(0.0, y) undefined/NaN on some drivers!).
  if (isSkin < 0.5 && isHair < 0.5) {
    vec3 halfRaw = lDir + viewDir;
    vec3 halfV = dot(halfRaw, halfRaw) > 1e-6 ? normalize(halfRaw) : nSurf;
    float smoothVal = 1.0 - rough;
    float specPow = mix(110.0, 14.0, rough * rough);
    float ndh = max(dot(nSurf, halfV), 0.0);
    float spec = ndh > 1e-4 ? pow(ndh, specPow) : 0.0;
    float celSpec = smoothstep(0.32, 0.64, spec) * (0.02 + 0.85 * metal + 0.26 * isProp) * smoothVal * smoothVal;
    vec3 specTint = mix(vec3(0.96, 0.98, 1.0), base + vec3(0.28), metal);
    col += specTint * celSpec * mix(mix(0.65, 1.6, materialLayer), 1.0, stageMode);

    vec3 refl = reflect(-viewDir, nSurf);
    float skyRefl = smoothstep(-0.15, 0.85, refl.y);
    col += mix(vec3(0.16, 0.24, 0.42), vec3(0.68, 0.82, 1.0), skyRefl) * metal * (0.3 + 0.7 * smoothVal) * 0.36;
  }

  // Hero stage rim lighting: crisp graphic sunset-apricot key rim + cool twilight skyline counter-rim
  // separating dark charcoal clothing cleanly from dark backgrounds!
  // Use smoothed toon normals on matte cloth (rough >= 0.72) so sharp decimated hoodie folds never spark white hairline speckles!
  float matteCloth = smoothstep(0.68, 0.86, rough) * (1.0 - metal);
  vec3 nRim = normalize(mix(nSurf, nToon, matteCloth));
  float fresnel = pow(max(1.0 - max(dot(nRim, viewDir), 0.0), 1e-4), 2.4);
  if (stageMode > 0.5) {
    vec3 sunDir = normalize(vec3(-0.72, 0.24, -0.62));
    // Crisp narrow anime edge rim (never washes matte dark cylinders or cloth in broad tan sheen!)
    float rimLo = mix(0.38, 0.62, matteCloth);
    float rimHi = mix(0.68, 0.86, matteCloth);
    float sunRim = smoothstep(rimLo, rimHi, fresnel) * smoothstep(0.05, 0.56, dot(nRim, sunDir));
    float clothDamp = mix(0.38, 0.11, matteCloth) * mix(1.0, 0.85, isHair);
    col += vec3(1.0, 0.68, 0.42) * sunRim * mix(clothDamp, 0.20, isSkin);

    vec3 skyRimDir = normalize(vec3(0.76, 0.34, -0.52));
    float skyRim = smoothstep(rimLo, rimHi, fresnel) * smoothstep(0.02, 0.56, dot(nRim, skyRimDir));
    col += vec3(0.46, 0.74, 1.0) * skyRim * mix(mix(0.34, 0.12, matteCloth), 0.16, isSkin);

    // Subtle cyan deck-pad up-bounce near sneakers and lower hem
    float upMask = clamp(-nRim.y * 0.5 + 0.5, 1e-4, 1.0);
    float lowMask = smoothstep(0.95, 0.0, vWorldPos.y);
    col += vec3(0.18, 0.76, 1.0) * pow(upMask, 1.9) * lowMask * 0.14 * (base + vec3(0.10));
  } else {
    #ifdef ACTOR_RIM
      col += base * actorStreetLight(vWorldPos) * 0.6 + actorRimLight(lDir, base, col, vWorldPos) * mix(1.0, 0.6, isSkin);
    #else
      // Match camera strong silhouette separation rim (keeps 55-80 px figures super readable over dark wet streets!)
      float matchRim = smoothstep(0.28, 0.62, fresnel) * smoothstep(-0.15, 0.65, nRim.y);
      col += vec3(0.92, 0.95, 1.0) * (matchRim * mix(0.42, 0.22, isSkin) + laneRim * smoothstep(0.24, 0.70, fresnel) * 0.27);
    #endif
    // Real dynamic light cast by nearby abilities onto figures!
    col += fxSurfaceLight(vWorldPos, nSurf, viewDir, base);
  }

  // Signature neon team LED glow with luminous white-hot core (matches crisp glowing cat ears & tail spinner!).
  vec3 ledCol = mix(teamColor, vec3(1.0), ledCore * smoothstep(0.55, 0.95, led));
  vec3 ledOff = mix(col, vec3(0.08, 0.08, 0.11), 0.78);
  col = mix(col, mix(ledOff, ledCol * mix(mix(1.08, ${EMISSIVE_GAIN.toFixed(2)}, materialLayer), 1.22, stageMode), ledPower), smoothstep(0.22, 0.56, led));

  // Crisp combat hit-flash feedback when struck in match (155 ms sharp highlight decay!).
  if (hitFlash > 0.004) {
    col = mix(col, vec3(1.0, 0.96, 1.0), hitFlash * 0.68) + vec3(0.46, 0.38, 0.48) * hitFlash;
  }

  // Guard against any driver-side derivative NaN so opaque meshes never drop color writes.
  if (!(col.r >= 0.0) || !(col.g >= 0.0) || !(col.b >= 0.0)) {
    col = base;
  }

  gl_FragColor = vec4(col * dim, 1.0);
  #include <colorspace_fragment>
}`;

const FIGURE_OUTLINE_VERT = /* glsl */ `
#include <common>
#include <skinning_pars_vertex>
attribute vec3 outlineNormal;
uniform float widthPx;
uniform vec2 resolution;
uniform float widthScale; // thinner on face/hands (0.55), fuller on silhouette/props (1.0..1.15)
varying vec2 vUv;
void main() {
  vUv = uv;
  vec3 objectNormal = outlineNormal;
  #include <skinbase_vertex>
  #include <skinnormal_vertex>
  #include <begin_vertex>
  #include <skinning_vertex>
  vec4 clip = projectionMatrix * modelViewMatrix * vec4(transformed, 1.0);
  vec3 nv = normalize(normalMatrix * objectNormal);
  vec2 nc = (projectionMatrix * vec4(nv, 0.0)).xy;
  float l = length(nc);
  // Subtle silhouette curvature & distance modulation for clean hand-inked line weight!
  float wMod = widthPx * widthScale;
  if (l > 1e-5) clip.xy += (nc / l) * wMod * 2.0 / resolution * clip.w;
  gl_Position = clip;
}`;

const FIGURE_OUTLINE_FRAG = /* glsl */ `
uniform sampler2D baseMap;
uniform vec2 exprOffset;
uniform vec3 inkColor;
uniform float tintMix;
uniform float dim;
varying vec2 vUv;
void main() {
  // Guilty Gear / Genshin coloured anime ink: blends deep plum-charcoal ink with a darkened saturated base colour!
  vec3 base = texture2D(baseMap, vUv + exprOffset).rgb;
  vec3 darkBase = pow(max(base, vec3(0.01)), vec3(1.35)) * 0.30;
  vec3 col = mix(inkColor, darkBase, tintMix);
  // Guard against any driver-side derivative NaN so opaque meshes never drop color writes.
  if (!(col.r >= 0.0) || !(col.g >= 0.0) || !(col.b >= 0.0)) {
    col = base;
  }

  gl_FragColor = vec4(col * dim, 1.0);
  #include <colorspace_fragment>
}`;

export interface FigureMaterialParams {
  baseMap: THREE.Texture;
  ledMap?: THREE.Texture;
  ormMap?: THREE.Texture;
  normalMap?: THREE.Texture | null;
  kind: FigureMaterialKind;
  teamColor: THREE.Color;
  stageMode: boolean;
  faceY: number;
  ledCore?: number;
  laneRim?: number;
}

export function createFigureMaterial(p: FigureMaterialParams): THREE.ShaderMaterial {
  const keyDir = p.stageMode
    ? new THREE.Vector3(-0.46, 0.34, 0.82).normalize()
    : toonLight.dir.value.clone();
  const keyCol = p.stageMode ? new THREE.Color(1.0, 0.985, 0.97) : toonLight.color.value.clone();
  return new THREE.ShaderMaterial({
    uniforms: {
      baseMap: { value: p.baseMap },
      ledMap: { value: p.ledMap ?? ZERO_LED_TEX },
      ormMap: { value: p.ormMap ?? NEUTRAL_ORM_TEX },
      normalMap: { value: p.normalMap ?? NEUTRAL_NORMAL_TEX },
      hasNormalMap: { value: p.normalMap ? 1.0 : 0.0 },
      matKind: { value: matKindCode(p.kind) },
      stageMode: { value: p.stageMode ? 1.0 : 0.0 },
      exprOffset: { value: new THREE.Vector2(0, 0) },
      teamColor: { value: p.teamColor.clone() },
      laneRim: { value: p.laneRim ?? 0 },
      ledCore: { value: p.ledCore ?? 0.42 },
      ledPower: { value: 1.0 },
      ...materialUniforms,
      ...celShadowUniforms,
      hitFlash: { value: 0.0 },
      dim: { value: 1.0 },
      faceY: { value: p.faceY },
      keyDir: { value: keyDir },
      keyColor: { value: keyCol },
      ...fxLightUniforms,
      // The close stage draws with a renderer of its own and has no actors' pass.
      ...(p.stageMode ? {} : actorRimUniforms),
    },
    defines: p.stageMode ? {} : actorRimDefines(),
    vertexShader: FIGURE_VERT,
    fragmentShader: FIGURE_FRAG,
  });
}

export function createFigureOutlineMaterial(
  baseMap: THREE.Texture,
  kind: FigureMaterialKind,
  sharedUniforms: { widthPx: { value: number }; resolution: { value: THREE.Vector2 }; inkColor: { value: THREE.Color } },
): THREE.ShaderMaterial {
  // Zero open-seam outline on inner face oval; bold crisp graphic anime ink across hair, hands, cloth & props!
  const widthScale = kind === "face" ? 0.0 : kind === "skin" ? 0.76 : kind === "hair" ? 0.86 : 1.10;
  return new THREE.ShaderMaterial({
    uniforms: {
      baseMap: { value: baseMap },
      exprOffset: { value: new THREE.Vector2(0, 0) },
      widthPx: sharedUniforms.widthPx,
      resolution: sharedUniforms.resolution,
      inkColor: sharedUniforms.inkColor,
      widthScale: { value: widthScale },
      tintMix: { value: kind === "hair" ? 0.42 : kind === "skin" ? 0.40 : 0.18 },
      dim: { value: 1.0 },
    },
    vertexShader: FIGURE_OUTLINE_VERT,
    fragmentShader: FIGURE_OUTLINE_FRAG,
    side: THREE.BackSide,
    polygonOffset: true,
    polygonOffsetFactor: 1,
    polygonOffsetUnits: 1,
  });
}

// =================================================================================================
// FLAGSHIP HERO ANIME SHADER (opt-in via heroRenderConfig.ts + per-figure maps)
// =================================================================================================

export interface HeroDepthRimUniforms {
  depthMap: { value: THREE.Texture };
  hasDepthRim: { value: number };
  viewportRes: { value: THREE.Vector2 };
  camNear: { value: number };
  camFar: { value: number };
  rimWidthPx: { value: number };
  rimDepthThresh: { value: number };
}

export function createHeroDepthRimUniforms(): HeroDepthRimUniforms {
  return {
    depthMap: { value: DUMMY_DEPTH_TEX },
    hasDepthRim: { value: 0.0 },
    viewportRes: { value: new THREE.Vector2(1600, 900) },
    camNear: { value: 0.1 },
    camFar: { value: 40.0 },
    rimWidthPx: { value: 2.5 },
    rimDepthThresh: { value: 0.12 },
  };
}

const HERO_DEPTH_VERT = /* glsl */ `
#include <common>
#include <skinning_pars_vertex>
void main() {
  #include <skinbase_vertex>
  #include <begin_vertex>
  #include <skinning_vertex>
  gl_Position = projectionMatrix * modelViewMatrix * vec4(transformed, 1.0);
}`;

const HERO_DEPTH_FRAG = /* glsl */ `
void main() {
  gl_FragColor = vec4(1.0);
}`;

/** Minimal depth-only skinned material for fast screen-space rim prepasses. */
export function createHeroDepthMaterial(): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({
    vertexShader: HERO_DEPTH_VERT,
    fragmentShader: HERO_DEPTH_FRAG,
    colorWrite: false,
    depthWrite: true,
    depthTest: true,
  });
}

const HERO_VERT = /* glsl */ `
#include <common>
#include <skinning_pars_vertex>
attribute vec3 toonNormal;
varying vec2 vUv;
varying vec3 vToonNormalW;
varying vec3 vSurfNormalW;
varying vec3 vWorldPos;
varying vec3 vLocalPos;
void main() {
  vUv = uv;
  vLocalPos = position;
  vec3 objectNormal = toonNormal;
  vec3 surfNormal = normal;
  #include <skinbase_vertex>
  #include <skinnormal_vertex>
  #ifdef USE_SKINNING
    surfNormal = vec4( skinMatrix * vec4( surfNormal, 0.0 ) ).xyz;
  #endif
  #include <begin_vertex>
  #include <skinning_vertex>
  vec4 wp = modelMatrix * vec4(transformed, 1.0);
  vWorldPos = wp.xyz;
  vToonNormalW = normalize(mat3(modelMatrix) * objectNormal);
  vSurfNormalW = normalize(mat3(modelMatrix) * surfNormal);
  gl_Position = projectionMatrix * viewMatrix * wp;
}`;

const HERO_FRAG = /* glsl */ `
uniform sampler2D baseMap;
uniform sampler2D ledMap;
uniform sampler2D ormMap;
uniform sampler2D normalMap;
uniform sampler2D rampMap;
uniform sampler2D faceDataMap;
uniform sampler2D hairShiftMap;
uniform sampler2D depthMap;

uniform float hasNormalMap;
uniform float hasFaceData;
uniform float hasHairShift;
uniform float hasDepthRim;

uniform float rampRow;        // 0..7 row in 8-row rampMap
uniform float isFace;         // 1.0 on front face oval
uniform float isSkin;         // 1.0 on face + body skin + hands
uniform float isHair;         // 1.0 on hair meshes
uniform float specStrength;   // material-true specular intensity
uniform float specPower;      // specular sharpness
uniform float partMetal;      // material metallic override/boost
uniform float envReflect;     // twilight sky reflection factor
uniform float rimStrength;    // per-part rim multiplier
uniform float emissiveScale;  // per-part LED brightness boost
uniform float matchLift;      // subtle readability lift for dark cloth at match distance

uniform float stageMode;      // 1.0 = close 3D stage, 0.0 = match camera
uniform vec2 exprScale;       // (1,1) for legacy pre-scaled 2x2 face UVs; (1/3,1/2) for normalized 3x2 hero face UVs
uniform vec2 exprOffset;      // expression atlas UV tile offset
uniform vec2 eyeLook;         // live eye gaze shift in normalized face-tile UV space (clamped inside sclera)
uniform float faceUvNormalized; // 1.0 when face UVs span [0..1]^2; 0.0 for legacy [0..0.5]^2
uniform float eyeLookEnabled; // 1.0 when eyes are open, 0.0 on blink/closed happy eyes
uniform vec3 headForward;     // live world-space head +Z forward axis
uniform vec3 headLeft;        // live world-space head +X left axis
uniform vec3 headUp;          // live world-space head +Y up axis

uniform vec3 keyDir;
uniform vec3 keyColor;
uniform vec3 ambientSky;
uniform vec3 ambientGround;
uniform vec3 rimKeyColor;
uniform vec3 rimFillColor;
uniform float rimIntensity;
uniform float shadowStrength;
uniform float emissiveGain;

uniform vec2 viewportRes;
uniform float camNear;
uniform float camFar;
uniform float rimWidthPx;
uniform float rimDepthThresh;

uniform vec3 teamColor;
uniform vec3 accentBounceColor;
uniform float ledCore;
uniform float ledPower;
uniform float emissivePulse;
uniform float hitFlash;
uniform float dim;
uniform float faceY;

varying vec2 vUv;
varying vec3 vToonNormalW;
varying vec3 vSurfNormalW;
varying vec3 vWorldPos;
varying vec3 vLocalPos;
${FX_LIGHT_SURFACE_GLSL}

float linearizeDepth(float z) {
  float ndc = z * 2.0 - 1.0;
  return (2.0 * camNear * camFar) / max(camFar + camNear - ndc * (camFar - camNear), 1e-4);
}

vec3 perturbNormal(vec3 N, vec3 pos, vec2 uv, vec3 mapN, float strength) {
  vec3 dp1 = dFdx(pos);
  vec3 dp2 = dFdy(pos);
  vec2 duv1 = dFdx(uv);
  vec2 duv2 = dFdy(uv);
  vec3 dp2perp = cross(dp2, N);
  vec3 dp1perp = cross(N, dp1);
  vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
  vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
  float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-8);
  mat3 TBN = mat3(T * invmax, B * invmax, N);
  vec3 tn = normalize(vec3(mapN.xy * strength, max(mapN.z, 0.15)));
  return normalize(TBN * tn);
}

vec3 sampleRamp(float uVal, float rowIdx) {
  float v = (rowIdx + 0.5) / 8.0;
  return texture2D(rampMap, vec2(clamp(uVal, 0.01, 0.99), v)).rgb * 1.08;
}

void main() {
  vec2 faceUvRaw = faceUvNormalized > 0.5
    ? clamp(vUv, vec2(0.002), vec2(0.998))
    : clamp(vUv * 2.0, vec2(0.002), vec2(0.998));

  vec4 faceMetaPre = (isFace > 0.5 && hasFaceData > 0.5)
    ? texture2D(faceDataMap, faceUvRaw)
    : vec4(0.5, 0.0, 0.0, 0.0);

  vec2 uvSample;
  if (isFace > 0.5 && faceUvNormalized > 0.5) {
    // Live rigid-iris gaze inside the painted sclera: faceMetaPre.a is 1.0 across the iris and tapers to 0
    // inside the uniform sclera margin so lashes, lids, brows, mouth and cheek plaster stay locked pixel-still.
    float gazeW = faceMetaPre.a * eyeLookEnabled;
    vec2 shiftedFaceUv = clamp(faceUvRaw - eyeLook * gazeW, vec2(0.002), vec2(0.998));
    uvSample = shiftedFaceUv * exprScale + exprOffset;
  } else {
    uvSample = vUv * exprScale + exprOffset;
  }

  vec3 base = texture2D(baseMap, uvSample).rgb;
  float led = texture2D(ledMap, vUv).r;
  vec3 orm = texture2D(ormMap, vUv).rgb;
  float ao = mix(1.0, clamp(orm.r, 0.55, 1.0), 0.70);
  float rough = clamp(orm.g, 0.08, 1.0);
  float metal = max(clamp(orm.b, 0.0, 1.0), partMetal);

  vec3 nToon = normalize(vToonNormalW) * (gl_FrontFacing ? 1.0 : -1.0);
  vec3 nSurf = normalize(vSurfNormalW) * (gl_FrontFacing ? 1.0 : -1.0);
  vec3 viewDir = normalize(cameraPosition - vWorldPos);
  vec3 lDir = normalize(keyDir);

  if (hasNormalMap > 0.5 && isSkin < 0.5) {
    vec3 mapN = texture2D(normalMap, vUv).xyz * 2.0 - 1.0;
    float nStr = mix(0.75, 0.35, isHair) * mix(0.60, 1.0, stageMode);
    nSurf = perturbNormal(nSurf, vWorldPos, vUv, mapN, nStr);
  }

  float ndlToon = dot(nToon, lDir);
  float ndlSurf = dot(nSurf, lDir);

  // -----------------------------------------------------------------------------------------------
  // 1. PER-MATERIAL RAMP SHADING + CONTROLLED FACE-SHADOW SDF THRESHOLD MAP
  // -----------------------------------------------------------------------------------------------
  vec3 rampTint;
  float litFactor = 1.0;
  float eyeMask = 0.0;
  float blushMask = 0.0;

  if (isFace > 0.5 && hasFaceData > 0.5) {
    // Symmetric Honkai/Genshin face SDF driven by live head bone orientation — zero dirty cheek/nose normals!
    vec2 hFwd = normalize(vec2(headForward.x, headForward.z) + vec2(1e-5, 0.0));
    vec2 hLeft = normalize(vec2(headLeft.x, headLeft.z) + vec2(1e-5, 0.0));
    vec2 lXZ = normalize(vec2(lDir.x, lDir.z) + vec2(1e-5, 0.0));
    float fDotL = dot(hFwd, lXZ);
    float leftDotL = dot(hLeft, lXZ);

    vec2 faceUv = faceUvRaw;
    // faceDataMap R is highest on u=1 (SUDO's left / +X); mirror when light comes from SUDO's right (-X).
    vec2 sdfUv = vec2(leftDotL < 0.0 ? (1.0 - faceUv.x) : faceUv.x, faceUv.y);
    float sdfVal = texture2D(faceDataMap, sdfUv).r;
    eyeMask = faceMetaPre.g;
    blushMask = faceMetaPre.b;
    float featherCtrl = faceUvNormalized > 0.5 ? 0.45 : faceMetaPre.a;

    // Flattering threshold curve: face stays luminous until key light swings past ~50 deg off front.
    float rawThresh = clamp(0.5 - 0.5 * fDotL, 0.0, 1.0);
    float biasedThresh = clamp((rawThresh - 0.10) * 1.08, 0.0, 1.0);
    float fw = max(fwidth(sdfVal) * 1.25, 0.022 + featherCtrl * 0.028);
    float faceLit = smoothstep(biasedThresh - fw, biasedThresh + fw, sdfVal);

    // Keep eyes crisp, bright, and luminous even when side-lit!
    float protectedLit = mix(faceLit, max(faceLit, 0.88), eyeMask);
    litFactor = protectedLit;

    // Map into face ramp row (0.46..0.56 carries the warm coral-peach subsurface terminator!).
    float uRamp = mix(0.24, 0.78, protectedLit);
    rampTint = sampleRamp(uRamp, rampRow);
  } else {
    float normalBlend = mix(0.42, 0.16, isHair);
    float shadeNdl = isSkin > 0.5 ? ndlToon : mix(ndlToon, ndlSurf, normalBlend);
    float aoInfluence = isSkin > 0.5 ? 0.10 : 0.34;
    float bias = isSkin > 0.5 ? 0.06 : (isHair > 0.5 ? 0.02 : -0.02);
    float rawShade = shadeNdl + bias - (1.0 - ao) * aoInfluence;

    // Anti-aliased cel ramp transition centered cleanly at u = 0.50 (terminator band in rampMap).
    float fw = max(fwidth(rawShade) * 0.75, 0.012);
    float softEdge = isSkin > 0.5 ? 0.075 : (isHair > 0.5 ? 0.055 : 0.042);
    float litStep = smoothstep(-softEdge - fw, softEdge + fw, rawShade);
    float deepStep = smoothstep(-0.48 - fw, -0.18 + fw, rawShade);
    litFactor = litStep;

    float uRamp = mix(mix(0.08, 0.38, deepStep), mix(0.56, 0.92, clamp(rawShade * 0.65 + 0.35, 0.0, 1.0)), litStep);
    // Preserve warm subsurface terminator band right around the shadow edge!
    float termBand = exp(-pow(rawShade / max(softEdge * 1.35, 0.04), 2.0));
    uRamp = mix(uRamp, 0.50, termBand * (isSkin > 0.5 ? 0.58 : 0.28));
    rampTint = sampleRamp(uRamp, rampRow);
  }

  vec3 shadedTint = mix(vec3(1.0), rampTint, shadowStrength);
  vec3 col = base * shadedTint * mix(vec3(1.0), keyColor, litFactor * 0.85 + 0.15);

  // Subtle hemisphere ambient colour harmony (cool twilight sky top, stage/road bounce below)
  float hemi = nToon.y * 0.5 + 0.5;
  vec3 hemiCol = mix(ambientGround, ambientSky, hemi);
  col += base * hemiCol * (1.0 - litFactor) * mix(0.09, 0.04, isSkin);

  // Cavity AO darkening strictly in deep cloth folds (keeps face & skin spotless!).
  col *= mix(1.0, ao, isSkin > 0.5 ? 0.08 : 0.34);

  // Face-specific eye catchlight sparkle & soft anime cheek blush warmth!
  if (isFace > 0.5) {
    float luma = dot(base, vec3(0.299, 0.587, 0.114));
    float catchlight = smoothstep(0.76, 0.95, luma) * eyeMask;
    float warmIris = smoothstep(0.14, 0.58, base.r - base.b) * eyeMask * (1.0 - catchlight);
    col += vec3(0.16, 0.15, 0.15) * catchlight;
    col += vec3(0.10, 0.06, 0.01) * warmIris * mix(0.7, 1.0, stageMode);
    col += vec3(0.055, 0.016, 0.018) * blushMask * base * mix(0.45, 0.85, stageMode);
  }

  // Match-distance readability lift for dark charcoal streetwear over dark wet asphalt
  if (stageMode < 0.5 && matchLift > 0.001) {
    float upperMask = smoothstep(0.45, 1.25, vLocalPos.y);
    col += (vec3(0.022, 0.028, 0.046) + base * 0.09) * matchLift * (0.45 + 0.55 * upperMask);
  }

  // -----------------------------------------------------------------------------------------------
  // 2. HAIR ANISOTROPIC DOUBLE-TIER ANGEL-RING SPECULAR BAND (seam-free head-space strand shift!)
  // -----------------------------------------------------------------------------------------------
  if (isHair > 0.5) {
    vec3 upRef = normalize(headUp + vec3(0.0, 1e-4, 0.0));
    vec3 hairBitangent = normalize(upRef - nToon * dot(upRef, nToon) + vec3(0.0, 1e-4, 0.0));
    vec3 halfRaw = lDir + viewDir;
    vec3 halfV = dot(halfRaw, halfRaw) > 1e-6 ? normalize(halfRaw) : nToon;

    // Seamless cylindrical azimuth around head so Tripo UV islands never fracture the angel ring!
    vec3 relN = vec3(dot(nToon, headLeft), dot(nToon, upRef), dot(nToon, headForward));
    float az = atan(relN.x, relN.z) * 0.31831 + 0.5;
    vec3 hShift = hasHairShift > 0.5
      ? texture2D(hairShiftMap, vec2(az * 2.2, vLocalPos.y * 1.1)).rgb
      : vec3(0.5, 0.5, 0.7);

    float shift1 = dot(hairBitangent, halfV) - 0.16 + (hShift.r - 0.5) * 0.16;
    float shift2 = dot(hairBitangent, halfV) + 0.08 + (hShift.g - 0.5) * 0.12;
    float viewFace = smoothstep(0.05, 0.50, dot(nToon, viewDir));
    float lightFace = smoothstep(-0.22, 0.28, ndlToon);

    // Crisp cel-stepped graphic anime angel-ring band (never washes bangs out to flat yellow!)
    float ring1 = smoothstep(0.072, 0.024, abs(shift1)) * viewFace * (0.65 + 0.35 * hShift.b);
    float ring2 = smoothstep(0.115, 0.042, abs(shift2)) * viewFace * 0.26;
    vec3 haloCol = mix(base * 1.18 + vec3(0.26, 0.16, 0.10), vec3(1.0, 0.88, 0.74), 0.52);
    float hairSpecGain = mix(0.75, 0.92, stageMode);
    col += haloCol * (ring1 * 0.44 + ring2 * 0.18) * lightFace * hairSpecGain;
  }

  // -----------------------------------------------------------------------------------------------
  // 3. MATERIAL-TRUE SPECULAR & SKY REFLECTION (headset, tail emitter, tablet, sneakers, lanyard)
  // -----------------------------------------------------------------------------------------------
  if (specStrength > 0.01 && isSkin < 0.5 && isHair < 0.5) {
    vec3 halfRaw = lDir + viewDir;
    vec3 halfV = dot(halfRaw, halfRaw) > 1e-6 ? normalize(halfRaw) : nSurf;
    float ndh = max(dot(nSurf, halfV), 0.0);
    float specRaw = ndh > 1e-4 ? pow(ndh, specPower) : 0.0;
    // Crisp anime cel highlight core + subtle smooth specular tail
    float celSpec = smoothstep(0.26, 0.58, specRaw) * 0.78 + specRaw * 0.22;
    float roughDamp = mix(1.0, 1.0 - rough * 0.35, 0.5);
    vec3 specCol = mix(vec3(0.96, 0.98, 1.02), base * 1.2 + vec3(0.25), metal);
    col += specCol * celSpec * specStrength * roughDamp * mix(0.75, 1.0, stageMode) * (0.25 + 0.75 * litFactor);

    if (envReflect > 0.01) {
      vec3 refl = reflect(-viewDir, nSurf);
      float skyT = smoothstep(-0.20, 0.80, refl.y);
      float fEnv = pow(max(1.0 - max(dot(nSurf, viewDir), 0.0), 1e-4), 2.2);
      vec3 envCol = mix(ambientGround * 0.85, ambientSky * 1.15, skyT);
      col += envCol * envReflect * (0.28 + 0.72 * fEnv) * mix(0.65, 1.0, stageMode);
    }
  }

  // -----------------------------------------------------------------------------------------------
  // 4. SCREEN-SPACE DEPTH-OFFSET RIM LIGHT (with crisp analytic Fresnel fallback on lower tiers)
  // -----------------------------------------------------------------------------------------------
  vec3 nRim = normalize(mix(nSurf, nToon, isSkin > 0.5 || specStrength < 0.12 ? 0.85 : 0.35));
  float fresnel = pow(max(1.0 - max(dot(nRim, viewDir), 0.0), 1e-4), 2.35);

  float rimMask = 0.0;
  if (hasDepthRim > 0.5) {
    vec2 screenUv = gl_FragCoord.xy / max(viewportRes, vec2(1.0));
    vec3 viewN = normalize((viewMatrix * vec4(nRim, 0.0)).xyz);
    vec2 nXY = viewN.xy;
    float nLen = length(nXY);
    vec2 dirPx = nLen > 1e-4 ? (nXY / nLen) * rimWidthPx : vec2(0.0);
    vec2 invRes = 1.0 / max(viewportRes, vec2(1.0));
    float dSelf = linearizeDepth(gl_FragCoord.z);
    // Smooth 3-tap fan along screen-space normal eliminates diagonal depth-buffer stair-stepping!
    vec2 orthoPx = vec2(-dirPx.y, dirPx.x) * 0.35;
    vec2 uv0 = clamp(screenUv + dirPx * invRes, vec2(0.001), vec2(0.999));
    vec2 uv1 = clamp(screenUv + (dirPx * 0.85 + orthoPx) * invRes, vec2(0.001), vec2(0.999));
    vec2 uv2 = clamp(screenUv + (dirPx * 0.85 - orthoPx) * invRes, vec2(0.001), vec2(0.999));
    float r0 = smoothstep(rimDepthThresh, rimDepthThresh * 3.5, linearizeDepth(texture2D(depthMap, uv0).r) - dSelf);
    float r1 = smoothstep(rimDepthThresh, rimDepthThresh * 3.5, linearizeDepth(texture2D(depthMap, uv1).r) - dSelf);
    float r2 = smoothstep(rimDepthThresh, rimDepthThresh * 3.5, linearizeDepth(texture2D(depthMap, uv2).r) - dSelf);
    float ssRim = (r0 * 0.50 + r1 * 0.25 + r2 * 0.25);
    // Gate smoothly by grazing Fresnel so depth rim reads as silky painted anime rim light, never blocky fringes.
    rimMask = max(ssRim * smoothstep(0.18, 0.68, fresnel), smoothstep(0.64, 0.90, fresnel) * 0.34);
  } else {
    float lo = stageMode > 0.5 ? 0.44 : 0.30;
    float hi = stageMode > 0.5 ? 0.78 : 0.66;
    rimMask = smoothstep(lo, hi, fresnel);
  }

  if (stageMode > 0.5) {
    // Sunset apricot key rim from left-rear + crisp twilight cyan skyline rim from right-rear
    vec3 keyRimDir = normalize(vec3(-0.78, 0.28, -0.56));
    vec3 fillRimDir = normalize(vec3(0.78, 0.34, -0.52));
    float kW = smoothstep(-0.12, 0.52, dot(nRim, keyRimDir));
    float fW = smoothstep(-0.12, 0.52, dot(nRim, fillRimDir));
    vec3 rimCol = rimKeyColor * kW * 0.74 + rimFillColor * fW * 0.68;
    // Subtle cyan deck-pad up-bounce near sneakers, socks & lower hem
    float upMask = clamp(-nRim.y * 0.5 + 0.5, 0.0, 1.0);
    float lowMask = smoothstep(0.95, 0.0, vWorldPos.y);
    col += ambientGround * pow(max(upMask, 1e-4), 1.8) * lowMask * 0.22 * (base + vec3(0.14));
    // Subtle magenta bounce light from her glowing tail spinner onto upper-right/left silhouette
    float spinSide = smoothstep(0.15, 0.80, nRim.x) * smoothstep(0.75, 1.55, vLocalPos.y);
    col += accentBounceColor * spinSide * fresnel * 0.18;
    col += rimCol * rimMask * rimStrength * rimIntensity * mix(0.62, 0.30, isSkin);
  } else {
    // Match camera crisp silhouette separation rim (keeps 55-80 px figures crystal clear on wet dark asphalt!)
    float topMask = smoothstep(-0.20, 0.60, nRim.y);
    vec3 mRimCol = mix(rimFillColor, rimKeyColor, clamp(dot(nRim, lDir) * 0.5 + 0.5, 0.0, 1.0));
    col += mRimCol * rimMask * (0.45 + 0.55 * topMask) * rimStrength * rimIntensity * mix(0.58, 0.22, isSkin);
    // The face keeps its painted shadow line: ability light only tints it, so cheeks and nose stay clean.
    col += fxSurfaceLight(vWorldPos, nSurf, viewDir, base) * mix(1.0, 0.4, isFace);
  }

  // -----------------------------------------------------------------------------------------------
  // 5. HDR EMISSIVE ACCENTS (cat-ear LEDs, tail joints, 8-segment spinner with action pulse!)
  // -----------------------------------------------------------------------------------------------
  float ledMask = smoothstep(0.20, 0.56, led);
  if (ledMask > 0.004) {
    // Keep saturated neon rose-magenta perimeter around a tight hot luminous core!
    vec3 ledCol = mix(teamColor, vec3(1.0, 0.90, 0.98), (ledCore * 0.66) * smoothstep(0.58, 0.96, led));
    vec3 ledOff = mix(col, vec3(0.08, 0.08, 0.12), 0.78);
    float hdrBoost = emissiveGain * emissiveScale * emissivePulse;
    col = mix(col, mix(ledOff, ledCol * hdrBoost, ledPower), ledMask);
  }

  // Crisp combat hit-flash feedback
  if (hitFlash > 0.004) {
    col = mix(col, vec3(1.0, 0.96, 1.0), hitFlash * 0.68) + vec3(0.46, 0.38, 0.48) * hitFlash;
  }

  if (!(col.r >= 0.0) || !(col.g >= 0.0) || !(col.b >= 0.0)) {
    col = base;
  }

  gl_FragColor = vec4(col * dim, 1.0);
  #include <colorspace_fragment>
}`;

const HERO_OUTLINE_VERT = /* glsl */ `
#include <common>
#include <skinning_pars_vertex>
attribute vec3 outlineNormal;
uniform float widthPx;
uniform vec2 resolution;
uniform float widthScale;
uniform float stageMode;
varying vec2 vUv;
void main() {
  vUv = uv;
  vec3 objectNormal = outlineNormal;
  #include <skinbase_vertex>
  #include <skinnormal_vertex>
  #include <begin_vertex>
  #include <skinning_vertex>
  vec4 wp = modelMatrix * vec4(transformed, 1.0);
  vec4 clip = projectionMatrix * viewMatrix * wp;
  vec3 nv = normalize(normalMatrix * objectNormal);
  vec2 nc = (projectionMatrix * vec4(nv, 0.0)).xy;
  float l = length(nc);
  // Gentle distance-adaptive line weight: keeps outlines clean at 55px match zoom and refined up close.
  float camDist = length(cameraPosition - wp.xyz);
  float distFactor = stageMode > 0.5
    ? clamp(2.6 / max(camDist, 1.2), 0.72, 1.15)
    : clamp(19.0 / max(camDist, 8.0), 0.76, 1.18);
  float wMod = widthPx * widthScale * distFactor;
  if (l > 1e-5 && wMod > 0.001) {
    clip.xy += (nc / l) * wMod * 2.0 / resolution * clip.w;
  }
  gl_Position = clip;
}`;

const HERO_OUTLINE_FRAG = /* glsl */ `
uniform sampler2D baseMap;
uniform vec2 exprScale;
uniform vec2 exprOffset;
uniform vec3 partInkColor;
uniform float tintMix;
uniform float dim;
varying vec2 vUv;
void main() {
  vec3 base = texture2D(baseMap, vUv * exprScale + exprOffset).rgb;
  vec3 darkBase = pow(max(base, vec3(0.01)), vec3(1.30)) * 0.34;
  vec3 col = mix(partInkColor, darkBase, tintMix);
  if (!(col.r >= 0.0) || !(col.g >= 0.0) || !(col.b >= 0.0)) {
    col = partInkColor;
  }
  gl_FragColor = vec4(col * dim, 1.0);
  #include <colorspace_fragment>
}`;

export interface HeroFigureMaterialParams {
  baseMap: THREE.Texture;
  ledMap?: THREE.Texture;
  ormMap?: THREE.Texture;
  normalMap?: THREE.Texture | null;
  rampMap?: THREE.Texture | null;
  faceDataMap?: THREE.Texture | null;
  hairShiftMap?: THREE.Texture | null;
  style: HeroPartStyle;
  faceAtlasMode?: "quad2x2" | "grid3x2";
  lighting?: FigureLightingUniforms;
  depthRim?: HeroDepthRimUniforms;
  teamColor: THREE.Color;
  accentBounceColor?: THREE.Color;
  stageMode: boolean;
  faceY: number;
  ledCore?: number;
}

export function createHeroFigureMaterial(p: HeroFigureMaterialParams): THREE.ShaderMaterial {
  const lit = p.lighting ?? matchFigureLighting;
  const dr = p.depthRim ?? createHeroDepthRimUniforms();
  const s = p.style;
  const isGrid3x2 = s.isFace && p.faceAtlasMode === "grid3x2";
  const initSlot = s.isFace ? resolveHeroFaceSlot("grin", p.faceAtlasMode ?? "quad2x2") : null;
  return new THREE.ShaderMaterial({
    uniforms: {
      baseMap: { value: p.baseMap },
      ledMap: { value: p.ledMap ?? ZERO_LED_TEX },
      ormMap: { value: p.ormMap ?? NEUTRAL_ORM_TEX },
      normalMap: { value: p.normalMap ?? NEUTRAL_NORMAL_TEX },
      rampMap: { value: p.rampMap ?? FALLBACK_RAMP_TEX },
      faceDataMap: { value: p.faceDataMap ?? NEUTRAL_FACE_DATA_TEX },
      hairShiftMap: { value: p.hairShiftMap ?? NEUTRAL_HAIR_SHIFT_TEX },
      depthMap: dr.depthMap,
      ...fxLightUniforms,

      hasNormalMap: { value: p.normalMap ? 1.0 : 0.0 },
      hasFaceData: { value: p.faceDataMap ? 1.0 : 0.0 },
      hasHairShift: { value: p.hairShiftMap ? 1.0 : 0.0 },
      hasDepthRim: dr.hasDepthRim,

      rampRow: { value: s.rampRow },
      isFace: { value: s.isFace ? 1.0 : 0.0 },
      isSkin: { value: s.isSkin ? 1.0 : 0.0 },
      isHair: { value: s.isHair ? 1.0 : 0.0 },
      specStrength: { value: s.specStrength },
      specPower: { value: s.specPower },
      partMetal: { value: s.metalness },
      envReflect: { value: s.envReflect },
      rimStrength: { value: s.rimStrength },
      emissiveScale: { value: s.emissiveScale ?? 1.0 },
      matchLift: { value: s.matchLift ?? 0.0 },

      stageMode: { value: p.stageMode ? 1.0 : 0.0 },
      exprScale: { value: new THREE.Vector2(initSlot ? initSlot.scale[0] : 1.0, initSlot ? initSlot.scale[1] : 1.0) },
      exprOffset: { value: new THREE.Vector2(initSlot ? initSlot.offset[0] : 0.0, initSlot ? initSlot.offset[1] : 0.0) },
      eyeLook: { value: new THREE.Vector2(0, 0) },
      faceUvNormalized: { value: isGrid3x2 ? 1.0 : 0.0 },
      eyeLookEnabled: { value: 1.0 },
      headForward: { value: new THREE.Vector3(0, 0, 1) },
      headLeft: { value: new THREE.Vector3(1, 0, 0) },
      headUp: { value: new THREE.Vector3(0, 1, 0) },

      keyDir: lit.keyDir,
      keyColor: lit.keyColor,
      ambientSky: lit.ambientSky,
      ambientGround: lit.ambientGround,
      rimKeyColor: lit.rimKeyColor,
      rimFillColor: lit.rimFillColor,
      rimIntensity: lit.rimIntensity,
      shadowStrength: lit.shadowStrength,
      emissiveGain: lit.emissiveGain,

      viewportRes: dr.viewportRes,
      camNear: dr.camNear,
      camFar: dr.camFar,
      rimWidthPx: dr.rimWidthPx,
      rimDepthThresh: dr.rimDepthThresh,

      teamColor: { value: p.teamColor.clone() },
      accentBounceColor: { value: (p.accentBounceColor ?? new THREE.Color("#ff55c8")).clone() },
      ledCore: { value: p.ledCore ?? 0.68 },
      ledPower: { value: 1.0 },
      emissivePulse: { value: 1.0 },
      hitFlash: { value: 0.0 },
      dim: { value: 1.0 },
      faceY: { value: p.faceY },
    },
    vertexShader: HERO_VERT,
    fragmentShader: HERO_FRAG,
  });
}

export function createHeroOutlineMaterial(
  baseMap: THREE.Texture,
  style: HeroPartStyle,
  stageMode: boolean,
  sharedUniforms: { widthPx: { value: number }; resolution: { value: THREE.Vector2 }; inkColor: { value: THREE.Color } },
  faceAtlasMode: "quad2x2" | "grid3x2" = "quad2x2",
): THREE.ShaderMaterial {
  const initSlot = style.isFace ? resolveHeroFaceSlot("grin", faceAtlasMode) : null;
  return new THREE.ShaderMaterial({
    uniforms: {
      baseMap: { value: baseMap },
      exprScale: { value: new THREE.Vector2(initSlot ? initSlot.scale[0] : 1.0, initSlot ? initSlot.scale[1] : 1.0) },
      exprOffset: { value: new THREE.Vector2(initSlot ? initSlot.offset[0] : 0.0, initSlot ? initSlot.offset[1] : 0.0) },
      widthPx: sharedUniforms.widthPx,
      resolution: sharedUniforms.resolution,
      widthScale: { value: stageMode ? style.outlineWidth : style.matchOutlineWidth },
      stageMode: { value: stageMode ? 1.0 : 0.0 },
      partInkColor: { value: new THREE.Color(style.outlineTint) },
      tintMix: { value: style.outlineTintMix },
      dim: { value: 1.0 },
    },
    vertexShader: HERO_OUTLINE_VERT,
    fragmentShader: HERO_OUTLINE_FRAG,
    side: THREE.BackSide,
    polygonOffset: true,
    polygonOffsetFactor: 1,
    polygonOffsetUnits: 1,
  });
}
