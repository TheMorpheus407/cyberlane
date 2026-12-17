// The material layer over the cel ramp: every surface answers light as what it is (steel, painted plate, enamel,
// rubber) while the picture stays banded and inked. One set of functions for units, structures and buildings, so a
// change of the look happens here and the shaders around it only say which maps they have.
import * as THREE from "three";

/** 1 draws the layer; 0 draws the plain two-step ramp (the low tier, and the build half of comparison stills). */
export const materialUniforms = { materialLayer: { value: 1 } };

/** Light sources of an asset must clear the bloom threshold of the HDR frame (1.14) to glow at all. */
export const EMISSIVE_GAIN = 1.55;

/**
 * Needs TOON_PARS before it. `Surface` is what a generated ORM map gives directly; `deriveSurface` reads it from the
 * albedo for assets whose bake kept only flat colour.
 */
export const MATERIAL_PARS = /* glsl */ `
  uniform float materialLayer;
  struct Surface {
    vec3 albedo;
    float rough;
    float metal;
    float plate;
  };
  // The cel bake of the field models left neutral greys (R = G = B): mid greys are bare steel, near black is rubber
  // and recess, light values are painted plate, anything with chroma is enamel. Each gets the hue the bake lost.
  Surface deriveSurface(vec3 base) {
    float mx = max(base.r, max(base.g, base.b));
    float mn = min(base.r, min(base.g, base.b));
    float enamel = smoothstep(0.05, 0.20, mx - mn);
    float plate = smoothstep(0.22, 0.48, mx) * (1.0 - enamel);
    float rubber = (1.0 - smoothstep(0.008, 0.020, mx)) * (1.0 - enamel);
    float steel = clamp(1.0 - plate - rubber - enamel, 0.0, 1.0);
    float lum = dot(base, vec3(0.2126, 0.7152, 0.0722));
    Surface s;
    s.albedo = base * (steel * vec3(0.62, 0.80, 1.22) + plate * vec3(1.05, 1.0, 0.92) + rubber * vec3(0.70, 0.85, 1.45))
      + max(mix(vec3(lum), base, 1.4), vec3(0.0)) * enamel;
    s.rough = steel * 0.36 + plate * 0.30 + rubber * 0.92 + enamel * 0.24;
    s.metal = steel * 0.9;
    s.plate = plate;
    return Surface(mix(base, s.albedo, materialLayer), mix(1.0, s.rough, materialLayer), s.metal * materialLayer, s.plate * materialLayer);
  }
  // One hard highlight and a wider soft one from the key light, and on metal the sky as two flat bands over a dark
  // ground. Widths follow the screen derivative, so normal-map detail moves the bands without sparkling.
  vec3 materialGloss(vec3 col, Surface s, vec3 n, vec3 viewDir, vec3 hue) {
    float gloss = (1.0 - s.rough) * materialLayer;
    vec3 halfDir = normalize(lightDir + viewDir);
    float sp = pow(max(dot(n, halfDir), 1e-4), mix(8.0, 96.0, gloss * gloss));
    float sw = max(fwidth(sp), 0.02);
    float core = smoothstep(0.56 - sw, 0.56 + sw, sp);
    float halo = smoothstep(0.16 - sw, 0.16 + sw, sp);
    vec3 specTint = mix(vec3(0.92, 0.96, 1.0), vec3(0.62, 0.80, 1.0) + hue * 0.22, s.metal);
    col += specTint * (core * 0.85 + halo * 0.10) * gloss * mix(0.45, 1.0, s.metal) * smoothstep(-0.15, 0.25, dot(n, lightDir));
    float up = reflect(-viewDir, n).y;
    float uw = max(fwidth(up), 0.01);
    vec3 sky = mix(vec3(0.015, 0.03, 0.10), vec3(0.09, 0.17, 0.42), smoothstep(0.45 - uw, 0.45 + uw, up));
    return mix(col, col * 0.78 + sky * smoothstep(-0.10 - uw, -0.10 + uw, up) * 0.20, s.metal * gloss);
  }
  // Two shadow steps whose colour belongs to the material: steel falls to blue, plate to a lavender that takes up the
  // accent (the team colour on a unit), everything else keeps the scene's shadow colours.
  // The last argument is 0 inside a cast shadow, which takes the first step of the same ramp.
  vec3 materialShade(Surface s, vec3 nrm, vec3 viewDir, vec3 accent, float castLit) {
    vec3 n = normalize(nrm) * (gl_FrontFacing ? 1.0 : -1.0);
    float ndl = dot(n, lightDir);
    float w = max(fwidth(ndl) * 0.75, 1e-4);
    float lit = smoothstep(th1 - w, th1 + w, ndl) * castLit;
    float mid = smoothstep(th2 - w, th2 + w, ndl);
    vec3 hue = accent / max(max(accent.r, max(accent.g, accent.b)), 1e-3);
    vec3 midTint = mix(mix(shadow1, vec3(0.44, 0.56, 1.0), s.metal), mix(vec3(0.66, 0.60, 0.92), hue, 0.24), s.plate);
    vec3 deepTint = mix(mix(shadow2, vec3(0.16, 0.24, 0.66), s.metal), mix(vec3(0.36, 0.33, 0.68), hue * 0.55, 0.40), s.plate);
    vec3 col = mix(s.albedo * deepTint, s.albedo * midTint, mid);
    col = mix(col, s.albedo * lightColor, lit);
    return mix(col, materialGloss(col, s, n, viewDir, hue), 0.3 + 0.7 * castLit);
  }
  // A light source as an area with intensity: brighter where the form faces the key light, hot towards its core.
  vec3 materialGlow(vec3 colour, vec3 nrm, float core) {
    float facing = smoothstep(-0.30, 0.55, dot(normalize(nrm), lightDir));
    return colour * mix(1.0, ${EMISSIVE_GAIN.toFixed(2)} * (0.74 + 0.30 * facing + 0.16 * core), materialLayer);
  }
`;

interface FactorTexture { texture: THREE.DataTexture; rough: number; metal: number }
const factorTextures = new Map<string, FactorTexture>();
const NEUTRAL_ROUGH = 214;

function writeFactors(entry: FactorTexture, on: boolean): void {
  const data = entry.texture.image.data as Uint8Array;
  data[1] = on ? Math.round(entry.rough * 255) : NEUTRAL_ROUGH;
  data[2] = on ? Math.round(entry.metal * 255) : 0;
  entry.texture.needsUpdate = true;
}

/**
 * The occlusion, roughness and metal texel of a part whose model carries only the two factors: without it every such
 * part (a thermos, a visor, a boot) answers light like matte cloth.
 */
export function factorOrmTexture(rough: number, metal: number): THREE.DataTexture {
  const key = `${rough.toFixed(3)}/${metal.toFixed(3)}`;
  let entry = factorTextures.get(key);
  if (!entry) {
    const texture = new THREE.DataTexture(new Uint8Array([255, NEUTRAL_ROUGH, 0, 255]), 1, 1);
    texture.colorSpace = THREE.NoColorSpace;
    entry = { texture, rough, metal };
    factorTextures.set(key, entry);
    writeFactors(entry, materialUniforms.materialLayer.value > 0.5);
  }
  return entry.texture;
}

export function setMaterialLayer(on: boolean): void {
  materialUniforms.materialLayer.value = on ? 1 : 0;
  for (const entry of factorTextures.values()) writeFactors(entry, on);
}
