import * as THREE from "three";
import { FX_LIGHT_SURFACE_GLSL, fxLightUniforms } from "../fxLights.ts";
import { ACTOR_RIM_GLSL, actorRimDefines, actorRimUniforms } from "../render/actorRim.ts";
import { outlineUniforms } from "../toon.ts";
import { coreUniforms } from "../vfxCoreOcclusion.ts";
import { CORE_CUTAWAY } from "../vfxCoreShader.ts";
import { HOLE_PARS, TOON_PARS, toonUniforms, worldUniforms } from "./shaderCommon.ts";
import { MATERIAL_PARS, materialUniforms } from "./materialLayer.ts";
import { CEL_SHADOW_GLSL, celShadowUniforms } from "../render/celShadow.ts";

const BAKED_SKIN = /* glsl */ `
  attribute float boneIdx;
  attribute vec4 iPose;
  attribute vec4 iAnim;
  attribute vec4 iTeam;
  uniform sampler2D boneTex;
  // Rigid skinning: every vertex follows one bone. A row of the texture is one frame (30 per second), three texels
  // per bone hold the first three rows of its matrix in model space.
  vec3 skinAt(float row, vec3 p, inout vec3 n, float wn) {
    int r0 = int(floor(row));
    float f = row - float(r0);
    int b = int(boneIdx + 0.5) * 3;
    vec4 a0 = texelFetch(boneTex, ivec2(b, r0), 0);
    vec4 a1 = texelFetch(boneTex, ivec2(b + 1, r0), 0);
    vec4 a2 = texelFetch(boneTex, ivec2(b + 2, r0), 0);
    if (f > 0.0) {
      a0 = mix(a0, texelFetch(boneTex, ivec2(b, r0 + 1), 0), f);
      a1 = mix(a1, texelFetch(boneTex, ivec2(b + 1, r0 + 1), 0), f);
      a2 = mix(a2, texelFetch(boneTex, ivec2(b + 2, r0 + 1), 0), f);
    }
    vec4 q = vec4(p, 1.0);
    n += wn * vec3(dot(a0.xyz, objNormal), dot(a1.xyz, objNormal), dot(a2.xyz, objNormal));
    return vec3(dot(a0, q), dot(a1, q), dot(a2, q));
  }
  vec3 bakedPosition(vec3 p, out vec3 n) {
    n = vec3(0.0);
    vec3 pa = skinAt(iAnim.x, p, n, iAnim.z);
    vec3 pos = pa * iAnim.z;
    if (iAnim.z < 0.999) pos += skinAt(iAnim.y, p, n, 1.0 - iAnim.z) * (1.0 - iAnim.z);
    return pos;
  }
  vec3 placeInstance(vec3 p) {
    float c = cos(iPose.z);
    float s = sin(iPose.z);
    p *= iPose.w;
    return vec3(p.x * c + p.z * s + iPose.x, p.y + iTeam.w, -p.x * s + p.z * c + iPose.y);
  }
  vec3 turnInstance(vec3 n) {
    float c = cos(iPose.z);
    float s = sin(iPose.z);
    return vec3(n.x * c + n.z * s, n.y, -n.x * s + n.z * c);
  }
`;

const unitVert = /* glsl */ `
  attribute vec3 toonNormal;
  attribute vec4 iFlash;
  varying vec2 vUv;
  varying vec3 vNormalW;
  varying vec3 vTeam;
  varying float vLed;
  varying vec4 vFlash;
  varying float vDepth;
  varying float vWorldY;
  varying vec3 vWorldPos;
  vec3 objNormal;
  ${BAKED_SKIN}
  void main() {
    vUv = uv;
    vTeam = iTeam.rgb;
    vLed = iAnim.w;
    vFlash = iFlash;
    objNormal = toonNormal;
    vec3 n;
    vec3 p = bakedPosition(position, n);
    vNormalW = turnInstance(n);
    vec4 w = modelMatrix * vec4(placeInstance(p), 1.0);
    vWorldY = w.y;
    vWorldPos = w.xyz;
    vec4 mv = viewMatrix * w;
    vDepth = -mv.z;
    gl_Position = projectionMatrix * mv;
  }
`;

const unitFrag = /* glsl */ `
  uniform sampler2D baseMap;
  uniform sampler2D ledMap;
  uniform float ledCore;
  varying vec2 vUv;
  varying vec3 vNormalW;
  varying vec3 vTeam;
  varying float vLed;
  varying vec4 vFlash;
  varying float vDepth;
  varying float vWorldY;
  varying vec3 vWorldPos;
  ${TOON_PARS}
  ${MATERIAL_PARS}
  ${CEL_SHADOW_GLSL}
  ${FX_LIGHT_SURFACE_GLSL}
  ${ACTOR_RIM_GLSL}
  #ifdef CORE_CUTAWAY
    ${HOLE_PARS}
    ${CORE_CUTAWAY}
  #endif
  void main() {
    ACTOR_DISTANCE_OUT
    vec3 base = texture2D(baseMap, vUv).rgb;
    vec4 ledTex = texture2D(ledMap, vUv);
    float led = ledTex.r;
    // Pixel-smooth shaded team-armor tint channel (stored in ledMap.g > ledMap.r, e.g. Marching Wrecker top cowl):
    // keeps Pit Wrecker's industrial olive-charcoal hood intact while cel-tinting Team A pink & Team B lime cleanly.
    float armorMask = clamp(ledTex.g - ledTex.r, 0.0, 1.0);
    float isTeam = clamp(step(0.18, vTeam.b) + step(0.85, vTeam.g), 0.0, 1.0);
    float lum = dot(base, vec3(0.299, 0.587, 0.114));
    vec3 tintedBase = mix(base, vTeam * mix(0.45, 1.25, smoothstep(0.06, 0.48, lum)), armorMask * isTeam * vLed * 0.90);
    vec3 viewDir = normalize(cameraPosition - vWorldPos);
    float castLit = celShadow(vWorldPos, normalize(vNormalW) * (gl_FrontFacing ? 1.0 : -1.0), lightDir);
    vec3 col = materialShade(deriveSurface(tintedBase), vNormalW, viewDir, vTeam * isTeam, castLit);
    #ifdef CORE_CUTAWAY
      // The Relay and the Wrecker are pale machines as tall as a house: under the fight's full key light they clip
      // to white against the night street. They take the dusk instead, and their foot plates sink into the wet
      // ground they stand on.
      col *= vec3(0.56, 0.63, 0.8) * mix(0.32, 1.0, smoothstep(0.08, 0.5, vWorldY));
    #endif
    float ledHot = smoothstep(0.85, 1.0, led);
    vec3 ledCol = materialGlow(mix(vTeam, vec3(1.0), ledCore * ledHot), vNormalW, ledHot);
    vec3 ledOff = mix(col, vec3(0.09, 0.09, 0.11), 0.75);
    col = mix(col, mix(ledOff, ledCol, vLed), smoothstep(0.25, 0.6, led));
    float rim = 1.0 - smoothstep(0.08, 0.35, abs((viewMatrix * vec4(normalize(vNormalW), 0.0)).z));
    col = mix(col, vFlash.rgb, vFlash.a * rim);
    col += fxSurfaceLight(vWorldPos, normalize(vNormalW), normalize(cameraPosition - vWorldPos), tintedBase);
    col += tintedBase * actorStreetLight(vWorldPos) * 0.6 + actorRimLight(lightDir, tintedBase, col, vWorldPos);
    if (cameraPosition.y < 0.0) {
      // Planar mirror pass: keep Relay spire and Wrecker from casting coarse bright white/lime smears
      // across ground text and nameplates; retain only compact subdued ground-contact glints.
      #ifdef CORE_CUTAWAY
        float ledMask = smoothstep(0.35, 0.65, led) * vLed;
        float hFade = 1.0 - smoothstep(0.65, 1.45, vWorldY);
        if (ledMask < 0.18 || hFade < 0.05) discard;
        gl_FragColor = vec4(vTeam * ledMask * hFade * 0.42, 1.0);
      #else
        float hFade = 1.0 - smoothstep(1.1, 1.9, vWorldY);
        if (hFade < 0.05) discard;
        gl_FragColor = vec4(col * 0.55 * hFade, 1.0);
      #endif
      #include <colorspace_fragment>
      return;
    }
    #ifdef CORE_CUTAWAY
      col = applyStructureXray(col, vDepth);
    #endif
    gl_FragColor = vec4(col, 1.0);
    #include <colorspace_fragment>
  }
`;

export function createUnitMaterial(base: THREE.Texture, led: THREE.Texture, boneTex: THREE.Texture, cutaway = false): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({
    defines: { ...(cutaway ? { CORE_CUTAWAY: 1 } : {}), ...actorRimDefines() },
    uniforms: {
      ...toonUniforms(),
      ...materialUniforms,
      ...celShadowUniforms,
      ...fxLightUniforms,
      ...actorRimUniforms,
      ...(cutaway ? {
        ...coreUniforms,
        holes: worldUniforms.holes,
        holeColors: worldUniforms.holeColors,
        holeCount: worldUniforms.holeCount,
        holeBox: worldUniforms.holeBox,
        holesOn: worldUniforms.holesOn,
      } : {}),
      baseMap: { value: base },
      ledMap: { value: led },
      boneTex: { value: boneTex },
      ledCore: { value: 0.25 },
    },
    vertexShader: unitVert,
    fragmentShader: unitFrag,
  });
}

const unitOutlineVert = /* glsl */ `
  attribute vec3 outlineNormal;
  uniform float widthPx;
  uniform vec2 resolution;
  varying float vDepth;
  vec3 objNormal;
  ${BAKED_SKIN}
  void main() {
    objNormal = outlineNormal;
    vec3 n;
    vec3 p = bakedPosition(position, n);
    vec4 w = modelMatrix * vec4(placeInstance(p), 1.0);
    vec4 mv = viewMatrix * w;
    vDepth = -mv.z;
    vec4 clip = projectionMatrix * mv;
    vec3 nv = normalize(mat3(viewMatrix) * turnInstance(n));
    vec2 nc = (projectionMatrix * vec4(nv, 0.0)).xy;
    float l = length(nc);
    if (l > 1e-5) clip.xy += (nc / l) * widthPx * 2.0 / resolution * clip.w;
    gl_Position = clip;
  }
`;

const unitOutlineFrag = /* glsl */ `
  uniform vec3 inkColor;
  varying float vDepth;
  #ifdef CORE_CUTAWAY
    ${HOLE_PARS}
    ${CORE_CUTAWAY}
  #endif
  void main() {
    vec3 col = inkColor;
    #ifdef CORE_CUTAWAY
      col = applyStructureXray(col, vDepth);
    #endif
    gl_FragColor = vec4(col, 1.0);
    #include <colorspace_fragment>
  }
`;

export function createUnitOutlineMaterial(boneTex: THREE.Texture, cutaway = false): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({
    defines: cutaway ? { CORE_CUTAWAY: 1 } : {},
    uniforms: {
      ...outlineUniforms,
      ...(cutaway ? {
        ...coreUniforms,
        holes: worldUniforms.holes,
        holeColors: worldUniforms.holeColors,
        holeCount: worldUniforms.holeCount,
        holeBox: worldUniforms.holeBox,
        holesOn: worldUniforms.holesOn,
      } : {}),
      boneTex: { value: boneTex },
    },
    vertexShader: unitOutlineVert,
    fragmentShader: unitOutlineFrag,
    side: THREE.BackSide,
    polygonOffset: true,
    polygonOffsetFactor: 1,
    polygonOffsetUnits: 1,
  });
}

/**
 * Mip chain for the three-channel structure mask: R and G max-filtered so
 * thin lights stay lit at distance, B the sequence position of the brightest G texel of each block.
 */
export function structLedTexture(img: HTMLImageElement | ImageBitmap): THREE.Texture {
  const W = img.width;
  const H = img.height;
  const c = document.createElement("canvas");
  c.width = W;
  c.height = H;
  const ctx = c.getContext("2d", { willReadFrequently: true }) as CanvasRenderingContext2D;
  ctx.drawImage(img as CanvasImageSource, 0, 0);
  let src = ctx.getImageData(0, 0, W, H);
  const levels: ImageData[] = [src];
  let w = W;
  let h = H;
  while (w > 1 || h > 1) {
    const nw = Math.max(1, w >> 1);
    const nh = Math.max(1, h >> 1);
    const dst = new ImageData(nw, nh);
    for (let y = 0; y < nh; y++) {
      for (let x = 0; x < nw; x++) {
        let r = 0;
        let g = -1;
        let b = 0;
        for (let dy = 0; dy < 2; dy++) {
          for (let dx = 0; dx < 2; dx++) {
            const sx = Math.min(w - 1, x * 2 + dx);
            const sy = Math.min(h - 1, y * 2 + dy);
            const o = (sy * w + sx) * 4;
            r = Math.max(r, src.data[o]);
            if (src.data[o + 1] > g || (src.data[o + 1] === g && src.data[o + 2] > b)) {
              g = src.data[o + 1];
              b = src.data[o + 2];
            }
          }
        }
        const o = (y * nw + x) * 4;
        dst.data[o] = r;
        dst.data[o + 1] = Math.max(g, 0);
        dst.data[o + 2] = b;
        dst.data[o + 3] = 255;
      }
    }
    levels.push(dst);
    src = dst;
    w = nw;
    h = nh;
  }
  const tex = new THREE.Texture();
  tex.image = levels[0];
  tex.mipmaps = levels as unknown as THREE.Texture["mipmaps"];
  tex.generateMipmaps = false;
  tex.minFilter = THREE.LinearMipmapLinearFilter;
  tex.magFilter = THREE.LinearFilter;
  tex.flipY = false;
  tex.colorSpace = THREE.NoColorSpace;
  tex.needsUpdate = true;
  return tex;
}
