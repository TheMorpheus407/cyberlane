import { LANE_STOCK, STREET_STOCK } from "./pavingStock.ts";
import { YARD_STOCK, type YardSurfaces } from "./yardSurfaces.ts";
import { EDGE_LIGHT, EDGE_NORMALS } from "./edgeFinish.ts";
import * as THREE from "three";
import type { ShopInterior } from "./shopInteriors.ts";
import type { WorldQuality } from "../render/quality.ts";
import { CEL_CONTACT_GLSL, CEL_RAMP_GLSL, CEL_SHADOW_GLSL, celShadowUniforms } from "../render/celShadow.ts";
import { opticsUniforms } from "../render/streetOptics.ts";
import { combatLightUniforms } from "../render/combatLights.ts";
import { presenceUniforms } from "../render/groundPresence.ts";
import { structureLight } from "./structureLight.ts";
import { fxLightUniforms } from "../fxLights.ts";
import { WET_STREET } from "./rainFilm.ts";
import { coreUniforms } from "../vfxCoreOcclusion.ts";
import { CORE_CUTAWAY } from "../vfxCoreShader.ts";
import { outlineUniforms } from "../toon.ts";
import { CLIP } from "../worldPlan.ts";
import { worldLightUniforms } from "../worldLight.ts";
import { FOG_GLSL, worldUniforms, TOON_PARS, HOLE_PARS, toonUniforms } from "./shaderCommon.ts";

export type KitClip = "none" | "floor" | "roof" | "wall" | "grass";
const CLIP_CODE: Record<KitClip, number> = { none: 0, floor: 1, roof: 2, wall: 3, grass: 4 };

const kitVert = /* glsl */ `
  attribute vec3 toonNormal;
  varying vec2 vUv;
  varying vec3 vNormalW;
  varying vec3 vW;
  #ifdef RAIL
    varying vec3 vFixture;
  #endif
  #ifdef SELF_TINT
    varying vec3 vTint;
  #endif
  #ifdef INTERIOR_MAP
    varying vec3 vLocalP;
    varying vec3 vViewLocal;
    varying vec3 vNormalLocal;
  #endif
  varying float vDepth;
  void main() {
    vUv = uv;
    mat4 m = modelMatrix;
    #ifdef USE_INSTANCING
      m = modelMatrix * instanceMatrix;
    #endif
    vec4 w = m * vec4(position, 1.0);
    vW = w.xyz;
    #ifdef RAIL
      vFixture = instanceColor;
    #endif
    #ifdef SELF_TINT
      vTint = instanceColor;
    #endif
    // Fitting a casting to a bend changes its length while its height and depth stay fixed.
    mat3 axes = mat3(m);
    vec3 squaredScale = vec3(dot(axes[0],axes[0]),dot(axes[1],axes[1]),dot(axes[2],axes[2]));
    vNormalW = axes * (toonNormal/max(squaredScale,vec3(1e-8)));
    #ifdef INTERIOR_MAP
      vLocalP = position;
      vec3 axLen = sqrt(max(squaredScale, vec3(1e-8)));
      mat3 invRot = transpose(mat3(axes[0] / axLen.x, axes[1] / axLen.y, axes[2] / axLen.z));
      vViewLocal = invRot * (w.xyz - cameraPosition);
      vNormalLocal = normalize(invRot * vNormalW);
    #endif
    vec4 mv = viewMatrix * w;
    vDepth = -mv.z;
    gl_Position = projectionMatrix * mv;
  }
`;

const kitFrag = /* glsl */ `
  #ifdef EXCHANGE_FLOOR
    uniform sampler2D plazaMap, berthMap;
    uniform vec2 berths[BERTH_COUNT];
    uniform vec3 courts[2];
  #endif
  uniform sampler2D baseMap;
  #ifdef EDGE_PBR
    uniform sampler2D edgeStock;
  #endif
  #ifdef PAVING
    uniform sampler2D surfaceMap;
    uniform sampler2D bakedLight;
    uniform sampler2D streetMarks;
  #endif
  uniform sampler2D ledMap;
  uniform float light;
  uniform float floorLight;
  uniform float roofLight;
  uniform vec3 ledColor;
  uniform float ledPower;
  #ifdef NEON_SIGN
    uniform vec3 signGlow;
  #endif
  #ifdef SELF_LIT
    uniform sampler2D emissiveMap;
    uniform float emissivePower;
  #endif
  #ifdef INTERIOR_MAP
    uniform sampler2D interiorMap;
    uniform sampler2D interiorNear;
    uniform vec4 interiorBox;   // xMin, xMax, yMin, yMax in model-local metres
    uniform float interiorDepth;
  #endif
  uniform mat4 eyeViewProj;
  uniform sampler2D walkMap;
  uniform float walkRange;
  uniform sampler2D kindMap;
  uniform vec4 kindMask;
  varying vec2 vUv;
  varying vec3 vNormalW;
  varying vec3 vW;
  #ifdef RAIL
    varying vec3 vFixture;
  #endif
  #ifdef SELF_TINT
    varying vec3 vTint;
  #endif
  #ifdef INTERIOR_MAP
    varying vec3 vLocalP;
    varying vec3 vViewLocal;
    varying vec3 vNormalLocal;
  #endif
  varying float vDepth;
  ${FOG_GLSL}
  ${YARD_STOCK}
  #if defined(PAVING) || defined(EDGE_PBR)
    uniform sampler2D reflections;
    uniform sampler2D rainGrain;
  #endif
  #ifdef PAVING
    ${LANE_STOCK}
    ${WET_STREET}
  #else
    uniform float uTime;
  #endif
  ${EDGE_NORMALS}
  ${TOON_PARS}
  ${CEL_SHADOW_GLSL}
  ${CEL_RAMP_GLSL}
  #ifdef PAVING
    ${CEL_CONTACT_GLSL}
  #endif
  #ifdef HOLES
    ${HOLE_PARS}
    ${CORE_CUTAWAY}
  #endif
  void main() {
    vec2 uvm = vW.xz / mapSize;
    #if CLIP != 0
      float d = (texture2D(walkMap, uvm).r * 2.0 - 1.0) * walkRange;
      #if CLIP == 1
        if (d >= ${CLIP.floorMax.toFixed(3)}) discard;
        // The corner where two paving stocks meet must still have an owner after bilinear filtering.
        vec4 stocks = texture2D(kindMap,uvm);
        float nearest = min(min(stocks.r,stocks.g),min(stocks.b,stocks.a));
        if (nearest >= 0.5 && d >= 0.0) discard;
        vec4 owner = nearest == stocks.a ? vec4(0,0,0,1) : nearest == stocks.r ? vec4(1,0,0,0) :
                     nearest == stocks.b ? vec4(0,0,1,0) : vec4(0,1,0,0);
        if (dot(owner,kindMask)<0.5) discard;
      #elif CLIP == 2
        if (d < ${CLIP.roofMin.toFixed(3)}) discard;
      #elif CLIP == 3
        if (d < ${CLIP.wallMin.toFixed(3)}) discard;
      #elif CLIP == 4
        if (d > 0.02) discard;
      #endif
    #endif
    float lightK = light;
    #ifdef FLOOR_LIGHT
      lightK *= floorLight;
    #endif
    #ifdef ROOF_LIGHT
      lightK *= roofLight;
    #endif
    vec3 base = texture2D(baseMap, vUv).rgb * lightK;
    #ifdef WORN_PAINT
      // The generator paints every worn edge of a prop pale. In the night's light the dark body sinks and those
      // lines alone would stand as a cage around the object; pale, weakly coloured paint keeps a quarter of its light
      // (the street's castings take the same cut in EDGE_LIGHT). Lit glass and neon come from the glow map.
      float paintLuma = dot(base, vec3(0.2126, 0.7152, 0.0722));
      float paintChroma = max(base.r, max(base.g, base.b)) - min(base.r, min(base.g, base.b));
      base *= mix(1.0, 0.24, smoothstep(0.05, 0.20, paintLuma) * (1.0 - smoothstep(0.25, 0.50, paintChroma)));
    #endif
    #ifdef PAVING
      #ifdef BUILD_LANE
        #ifdef LOW_DETAIL
          vec2 buildRoad = vW.xz / 14.0;
          vec4 finish = vec4(mix(texture2D(surfaceMap, buildRoad).rgb,
            texture2D(surfaceMap, mat2(0.8, 0.6, -0.6, 0.8) * buildRoad * 0.68).rgb, 0.33), 0.5);
        #else
          vec4 finish = texture2D(surfaceMap, vW.xz / 5.8);
          // Match playable build's road.webp linear RGB mean [0.0197, 0.0339, 0.0727] and mottling contrast
          // from HEAD road.webp linear RGB mean [0.0158, 0.0302, 0.0658].
          finish.rgb = max((finish.rgb - vec3(0.0158, 0.0302, 0.0658)) * 1.42 + vec3(0.0197, 0.0339, 0.0727), vec3(0.002, 0.004, 0.010));
        #endif
      #elif defined(BUILD_ALLEY)
        vec4 finish = texture2D(surfaceMap, vW.xz / 5.8);
        finish.rgb = max((finish.rgb - vec3(0.0307, 0.0417, 0.0719)) * 1.28 + vec3(0.0280, 0.0419, 0.0809), vec3(0.004, 0.006, 0.014));
      #elif defined(LANE_SURFACE)
        vec4 finish = asphalt(vW.xz);
      #else
        vec4 finish = texture2D(surfaceMap, vW.xz / 5.8);
      #endif
      vec3 stock = finish.rgb;
      ${STREET_STOCK}
      #ifdef SERVICE_COURTS
        stock=yardCoat(stock,vW.xz);
      #endif
      #if CLIP == 1
        vec4 ink = texture2D(streetMarks, uvm);
        float pit = texture2D(rainGrain, vW.xz * 0.88).r;
        float paint = ink.a * (0.83 + 0.17*smoothstep(0.19,0.52,pit));
        vec3 aggregate = mix(stock, vec3(0.025,0.033,0.052),kindMask.x * 0.48);
        #ifdef BUILD_LANE
          base = mix(aggregate * 1.30, ink.rgb, paint);
        #elif defined(BUILD_ALLEY)
          base = mix(aggregate * 1.24, ink.rgb, paint);
        #else
          base = mix(aggregate * floorLight, ink.rgb, paint);
        #endif
        base *= mix(0.74, 1.0, smoothstep(0.0, 0.78, -d));
      #elif CLIP == 2
        base = stock * roofLight * 0.78;
      #else
        vec4 ink = texture2D(streetMarks, uvm);
        base = mix(stock * 0.91, ink.rgb, ink.a * 0.82);
      #endif
      base *= texture2D(bakedLight, uvm).rgb;
    #endif
    vec3 n=normalize(vNormalW);
    #ifdef EDGE_NORMAL
      n=edgeDirection(n);
    #endif
    #ifdef PAVING
      vec3 col = toonShade(base,n);
    #else
      vec3 col = celRamp(base, n, vW);
    #endif
    #if defined(PAVING) && CLIP != 2
      #ifdef BUILD_LANE
        float filmRaw = texture2D(surfaceMap, vW.xz / 5.8, 2.0).a;
        float filmSample = clamp((filmRaw - 0.50) * 1.80 + 0.41, 0.12, 0.96);
        col = wetStreet(col, vW.xz, filmSample);
      #elif defined(BUILD_ALLEY)
        float filmRaw = texture2D(surfaceMap, vW.xz / 5.8, 2.0).a;
        float filmSample = clamp((filmRaw - 0.545) * 1.55 + 0.65, 0.18, 0.96);
        col = wetStreet(col, vW.xz, filmSample);
      #else
        col = wetStreet(col, vW.xz, finish.a);
        #if CLIP == 1
          // Keep painted asphalt lane dashes and curb markings cleanly legible under the glossy rain film.
          col = mix(col, max(col * 0.72 + ink.rgb * vec3(0.62, 0.68, 0.78), ink.rgb * vec3(0.36, 0.42, 0.54)), paint * 0.72);
        #endif
      #endif
      // The cast shadow lies on the finished street, over its reflections, as one flat shape; rings and telegraphs
      // are drawn over it.
      col = celShadowTone(col, celGroundLit(vW, lightDir));
      #ifdef EXCHANGE_FLOOR
        // Calm, recessed Core platform tech track (cool steel-cyan rim + muted team dashes, strictly below bloom & figure rings).
        float coreR = length(relCourt);
        float groove = smoothstep(0.36, 0.04, abs(coreR - 5.45)) * 0.34;
        col *= (1.0 - groove);
        float outerRing = smoothstep(0.075, 0.014, abs(coreR - 5.65));
        float outerHalo = smoothstep(0.22, 0.0, abs(coreR - 5.65)) * 0.08;
        float innerRing = smoothstep(0.050, 0.010, abs(coreR - 5.20));
        float panelArc = smoothstep(0.042, 0.010, abs(coreR - 4.72)) * 0.16;
        float ang = atan(relCourt.y, relCourt.x);
        float dash = smoothstep(0.80, 0.91, cos(ang * 12.0));
        vec3 teamAccent = isTeamA ? vec3(0.68, 0.14, 0.38) : vec3(0.46, 0.66, 0.12);
        vec3 ringGlow = vec3(0.08, 0.32, 0.62) * (outerRing * 0.66 + outerHalo + innerRing * 0.30 + panelArc)
                      + teamAccent * smoothstep(0.068, 0.012, abs(coreR - 5.42)) * dash * 0.72;
        col += ringGlow;
      #endif
    #elif defined(PAVING) && CLIP == 2
      vec3 spill = texture2D(reflections,uvm).rgb;
      float patina = texture2D(rainGrain,vW.xz * vec2(0.36,0.86)).b;
      // Shop and lamp light lies on the wet sidewalks as pools that keep their colour: the peak is compressed, so a
      // row of lamps never turns a deck into one bright band.
      vec3 pooled = spill / (vec3(1.0) + spill * 1.6);
      // Wet stone is dark and returns the light from its film, in the light's own colour: an even wash of it reads
      // as dry, pale concrete.
      float pooledGrey = dot(pooled, vec3(0.3, 0.5, 0.2));
      pooled = max(mix(vec3(pooledGrey), pooled, 1.6), vec3(0.0));
      float film = smoothstep(0.3, 0.75, patina);
      col = col * 0.62 + pooled * (0.07 + 0.95 * film * film) + vec3(0.005,0.010,0.022) * patina;
      col = celShadowTone(col, celGroundLit(vW, lightDir));
    #endif
    ${EDGE_LIGHT}
    #ifdef NEON_SIGN
      // Glowing brand sign faces emit vivid animated HDR neon radiance while bolted steel housings stay dark metal.
      vec3 rawTex = texture2D(baseMap, vUv).rgb;
      float maxC = max(rawTex.r, max(rawTex.g, rawTex.b));
      float minC = min(rawTex.r, min(rawTex.g, rawTex.b));
      float chroma = maxC - minC;
      float frontFace = smoothstep(0.24, 0.68, n.z);
      float tubeSide = (1.0 - smoothstep(0.28, 0.72, -n.z)) * smoothstep(0.28, 0.56, chroma) * smoothstep(0.42, 0.76, maxC);
      float brightFace = smoothstep(0.14, 0.46, maxC) * (0.50 + 0.50 * smoothstep(0.05, 0.24, chroma));
      float glowMask = clamp(frontFace * brightFace + tubeSide * 0.78, 0.0, 1.0);
      // Subtle animated hologram scanline shimmer + calm neon tube pulse
      float signPhase = fract(sin(dot(floor(vW.xz * 0.5), vec2(12.9898, 78.233))) * 43758.5453) * 6.283;
      float scan = 0.94 + 0.06 * sin(vW.y * 28.0 - uTime * 5.2 + signPhase);
      float hum = 0.95 + 0.05 * sin(uTime * 2.4 + signPhase);
      float coolOverride = smoothstep(0.24, 0.52, signGlow.b - signGlow.r);
      // Keep cyan/cobalt neon boxes (GLOSS, SIRENE, OVERVOLT, KESTREL) richly tinted even when their source texture is monochrome!
      vec3 neonBase = mix(rawTex * 2.25, signGlow * max(maxC, 0.42) * 2.35, coolOverride * 0.85);
      vec3 neonCore = mix(max(rawTex * 1.35, signGlow * maxC) * 2.75, signGlow * (0.42 + maxC * 1.95) * 1.45, coolOverride * 0.65);
      vec3 neon = mix(neonBase, neonCore, 0.54) * scan * hum;
      // Subtle glowing box faceplate aura on cool neon signs so dark housings read as backlit cyan signs, never black boxes.
      float facePanel = frontFace * coolOverride * (1.0 - glowMask) * 0.48;
      col = mix(col * 0.68 + signGlow * facePanel, neon, glowMask);
    #endif
    #ifdef SELF_LIT
      vec3 emTex = texture2D(emissiveMap, vUv).rgb;
      float emL = max(emTex.r, max(emTex.g, emTex.b));
      // Strip accidental hot-magenta pixels from scenery emissive textures (team magenta stays strictly reserved for Allies!).
      float magCue = smoothstep(0.12, 0.34, min(emTex.r, emTex.b) - emTex.g * 1.15);
      emTex = mix(emTex, vec3(0.22, 0.80, 1.0) * emL, magCue * 0.92);
      // Enrich jewel-toned amber & cobalt chroma in self-lit storefronts so bright windows glow molten gold/sapphire, never bleached white.
      float emLuma = dot(emTex, vec3(0.2126, 0.7152, 0.0722));
      emTex = max(mix(vec3(emLuma), emTex, 1.24), vec3(0.0));
      #ifdef SELF_TINT
        // Per-instance colour shift on curb bollard lanterns (warm amber & electric cyan).
        float emLum = dot(emTex, vec3(0.28, 0.58, 0.14));
        emTex = mix(emTex, vTint * max(emLum * 1.45, emL * 0.95), 0.88);
      #endif
      float selfPulse = 0.97 + 0.03 * sin(uTime * 1.9 + vW.x * 0.45);
      // Keep interior window details crisp and readable while glowing neon headers stay vibrant HDR.
      col = mix(col * 0.88, emTex * emissivePower * 0.94 * selfPulse, smoothstep(0.08, 0.34, emL));
      col += emTex * emissivePower * 0.14 * smoothstep(0.42, 0.90, emL);
      #ifdef INTERIOR_MAP
        // The room behind the ground-floor glazing, on two painted layers: the lit rear wall deep in the room and,
        // a pace behind the pane, the counter, the people and the hanging lamps. The game's camera looks down
        // steeply, so the room is tipped towards it (the view's fall is taken at a fifth): the eye meets the people
        // from behind instead of the floor. As the camera travels along the lane the near layer slides against the
        // rear wall, and both behind the frame of the window.
        float frontWin = smoothstep(0.58, 0.82, vNormalLocal.z) * (1.0 - smoothstep(0.84, 0.95, vLocalP.z));
        float inWinX = smoothstep(interiorBox.x, interiorBox.x + 0.08, vLocalP.x)
                     * (1.0 - smoothstep(interiorBox.y - 0.08, interiorBox.y, vLocalP.x));
        float inWinY = smoothstep(interiorBox.z, interiorBox.z + 0.08, vLocalP.y)
                     * (1.0 - smoothstep(interiorBox.w - 0.08, interiorBox.w, vLocalP.y));
        float paneMask = frontWin * inWinX * inWinY;
        if (paneMask > 0.01) {
          float roomW = max(interiorBox.y - interiorBox.x, 0.5);
          float roomH = max(interiorBox.w - interiorBox.z, 0.5);
          vec3 rdRaw = normalize(vViewLocal);
          vec3 rd = normalize(vec3(rdRaw.x, rdRaw.y * 0.2, min(rdRaw.z, -0.2)));
          vec2 pane = vec2(vLocalP.x - interiorBox.x, vLocalP.y - interiorBox.z);
          vec2 slide = rd.xy / -rd.z;
          vec2 atRear = pane + slide * interiorDepth * 0.8;
          vec2 atNear = pane + slide * interiorDepth * 0.24;
          // Each layer is painted wider than the pane, so it has something to show when it slides.
          vec2 rearUv = clamp(vec2(0.5 + (atRear.x / roomW - 0.5) * 0.78, atRear.y / roomH), vec2(0.01), vec2(0.99));
          vec2 nearUv = clamp(vec2(0.5 + (atNear.x / roomW - 0.5) * 0.9, atNear.y / roomH), vec2(0.01), vec2(0.99));
          vec3 rear = texture2D(interiorMap, rearUv).rgb;
          vec4 near = texture2D(interiorNear, nearUv);
          // The side walls of the room fall into shadow, so it has corners.
          float wall = smoothstep(0.0, 0.07, min(atRear.x, roomW - atRear.x) / roomW);
          // The rear wall is the room's light; in front of it bodies and furniture stay dark and only their own
          // lamps shine.
          vec3 lit = rear * (0.45 + 0.75 * rear) * emissivePower * 1.25 * mix(0.45, 1.0, wall);
          float nearGlow = smoothstep(0.45, 0.95, max(near.r, max(near.g, near.b)));
          lit = mix(lit, near.rgb * mix(0.28, 1.9, nearGlow) * emissivePower, near.a);
          float fresGlass = pow(clamp(1.0 - abs(dot(normalize(vNormalLocal), -rdRaw)), 0.0, 1.0), 2.8);
          col = mix(col, lit * selfPulse + vec3(0.22, 0.48, 0.88) * fresGlass * 0.1, paneMask * 0.94);
          emL = max(emL, paneMask * dot(lit, vec3(0.3, 0.5, 0.2)) * 0.7);
        }
      #endif
    #endif
    #ifdef LED
      float led = texture2D(ledMap, vUv).r;
      vec3 ledCol = mix(ledColor, vec3(1.0), 0.25 * smoothstep(0.85, 1.0, led));
      col = mix(col, mix(mix(col, vec3(0.09, 0.09, 0.11), 0.75), ledCol, ledPower), smoothstep(0.25, 0.6, led));
    #endif
    // In the planar mirror pass (cameraPosition.y < 0), tag solid walls/roofs/curbs with alpha 0.25 so the mirror
    // sampler never blurs exterior neon across an opaque barrier rim, while allowing tall two-storey storefronts,
    // upper signs, and deeper alley lights (eyeY up to 4.5) to reflect honestly across the entire wet lane.
    float outAlpha = 1.0;
    if (cameraPosition.y < 0.0) {
      // What stands below the road (the lower promenade) is no part of what the road mirrors.
      if (vW.y < 0.0) discard;
      vec4 eyeClip = eyeViewProj * vec4(vW, 1.0);
      float eyeY = eyeClip.y / max(eyeClip.w, 0.001);
      float eyeX = abs(eyeClip.x / max(eyeClip.w, 0.001));
      float inView = smoothstep(4.60, 2.20, eyeY) * smoothstep(1.50, 1.02, eyeX);
      #if defined(NEON_SIGN)
        col *= inView * 1.15;
        outAlpha = inView > 0.08 ? 1.0 : 0.25;
      #elif defined(SELF_LIT)
        col = mix(vec3(0.0), col * 1.10, inView * smoothstep(0.06, 0.24, emL));
        outAlpha = (emL > 0.08 && inView > 0.08) ? 1.0 : 0.25;
      #elif defined(SOLID_BARRIER) || CLIP == 2 || CLIP == 3 || defined(EDGE_PBR)
        col = vec3(0.0);
        outAlpha = 0.25;
      #else
        outAlpha = 0.25;
      #endif
    }
    vec3 fogged = applyFog(col, vW.xz);
    // Keep glowing signage and self-lit roadside fixtures vivid on the unwalkable curb side of the vision grid
    // (matching BuildingMesh's emissive fog retention so bases, lanes, and skyline towers never grey out behind fog).
    #if defined(NEON_SIGN)
      fogged = mix(fogged, col, mix(0.45, 0.92, glowMask));
    #elif defined(SELF_LIT)
      fogged = mix(fogged, col, mix(0.38, 0.92, smoothstep(0.08, 0.42, emL)));
    #endif
    #ifdef HOLES
      if (cameraPosition.y >= 0.0 && vW.y >= 0.10) {
        fogged = applyStructureXray(fogged, vDepth);
      }
    #endif
    gl_FragColor = vec4(fogged, outAlpha);
    #include <colorspace_fragment>
  }
`;

export interface KitMaterialOptions {
  base: THREE.Texture;
  clip: KitClip;
  surface?: THREE.Texture;
  yards?: YardSurfaces | null;
  plaza?: { texture: THREE.Texture; courts: THREE.Vector3[]; berth: THREE.Texture; spawns: THREE.Vector2[] };
  bakedLight?: THREE.Texture;
  marks?: THREE.Texture;
  finish?: { normal: THREE.Texture; orm: THREE.Texture };
  /** A normal map without the casting treatment (props, signs, machines). */
  relief?: THREE.Texture;
  reflections?: THREE.Texture;
  rainGrain?: THREE.Texture;
  rail?: boolean;
  solidBarrier?: boolean;
  signGlow?: THREE.Color | null;
  selfLit?: { map: THREE.Texture; power?: number; tint?: boolean } | null;
  interior?: ShopInterior | null;
  detail?: WorldQuality;
  /** Playable-build calm continuous wet-sheet road treatment (Backstreet's wide lane). */
  buildLane?: boolean;
  /** Playable-build continuous wet stone treatment (Backstreet's side alleys). */
  buildAlley?: boolean;
  /** Floor tiles: the channel of their floor kind in the kind field (0 lane, 1 alley, 2 trench, 3 base). */
  kind?: number;
  /** Which brightness value multiplies the colour. */
  lightGroup?: "floor" | "roof" | null;
  led?: { map: THREE.Texture; color: THREE.Color } | null;
  holes?: boolean;
  side?: THREE.Side;
}

export function createKitMaterial(o: KitMaterialOptions): THREE.ShaderMaterial {
  const mask = new THREE.Vector4(o.kind === 0 ? 1 : 0, o.kind === 1 ? 1 : 0, o.kind === 2 ? 1 : 0, o.kind === 3 ? 1 : 0);
  const defines: Record<string, string | number> = { CLIP: CLIP_CODE[o.clip] };
  if (o.lightGroup === "floor") defines.FLOOR_LIGHT = 1;
  if (o.lightGroup === "roof") defines.ROOF_LIGHT = 1;
  if (o.surface) defines.PAVING = 1;
  if (o.plaza && o.plaza.spawns.length) {
    defines.EXCHANGE_FLOOR = 1;
    defines.BERTH_COUNT = o.plaza.spawns.length;
  }
  if (o.buildLane) defines.BUILD_LANE = 1;
  else if (o.buildAlley) defines.BUILD_ALLEY = 1;
  else if (o.kind === 0) defines.LANE_SURFACE = 1;
  if (o.clip === "floor" || (o.surface && o.lightGroup === "floor")) defines.GROUND_FOG = 1;
  if (o.detail === "low") defines.LOW_DETAIL = 1;
  if (o.rail) defines.RAIL = 1;
  if (o.solidBarrier) defines.SOLID_BARRIER = 1;
  if (o.signGlow) defines.NEON_SIGN = 1;
  if (o.selfLit) {
    defines.SELF_LIT = 1;
    if (o.selfLit.tint) defines.SELF_TINT = 1;
  }
  if (o.interior && o.detail !== "low") defines.INTERIOR_MAP = 1;
  if (o.finish && o.detail !== "low") defines.EDGE_PBR = 1;
  if ((o.finish && o.detail === "high") || (o.relief && o.detail !== "low")) defines.EDGE_NORMAL = 1;
  if (o.relief && !o.signGlow) defines.WORN_PAINT = 1;
  if (o.led) defines.LED = 1;
  if (o.yards) defines.SERVICE_COURTS=o.yards.regions.length;
  if (o.holes) {
    defines.HOLES = 1;
    defines.CORE_CUTAWAY = 1;
  }
  return new THREE.ShaderMaterial({
    defines,
    transparent: false,
    depthWrite: true,
    uniforms: {
      ...toonUniforms(),
      ...opticsUniforms,
      ...combatLightUniforms,
      ...presenceUniforms,
      ...celShadowUniforms,
      ...structureLight,
      ...fxLightUniforms,
      ...coreUniforms,
      holesOn:worldUniforms.holesOn,
      baseMap: { value: o.base },
      bakedLight: { value: o.bakedLight ?? null },
      reflections: { value: o.reflections ?? null },
      rainGrain: { value: o.rainGrain ?? null },
      surfaceMap: { value: o.surface ?? null },
      yardIndex: {value:o.yards?.index ?? null},yardAtlas:{value:o.yards?.atlas ?? null},
      serviceCourts:{value:o.yards?.regions ?? []},
      plazaMap: { value: o.plaza?.texture ?? null },
      berthMap: { value: o.plaza?.berth ?? null },
      berths: { value: o.plaza?.spawns ?? [] },
      courts: { value: o.plaza?.courts ?? [] },
      edgeNormal: { value: o.finish?.normal ?? o.relief ?? null },
      edgeStock: { value: o.finish?.orm ?? null },
      streetMarks: { value: o.marks ?? null },
      ledMap: { value: o.led?.map ?? null },
      ledColor: { value: o.led?.color ?? new THREE.Color(1, 1, 1) },
      ledPower: { value: 1 },
      signGlow: { value: o.signGlow ?? new THREE.Color(1, 1, 1) },
      emissiveMap: { value: o.selfLit?.map ?? null },
      emissivePower: { value: o.selfLit?.power ?? 2.3 },
      interiorMap: { value: o.interior?.rear ?? null },
      interiorNear: { value: o.interior?.near ?? null },
      interiorBox: { value: o.interior?.box ?? new THREE.Vector4(-2.5, 2.5, 0.2, 2.2) },
      interiorDepth: { value: o.interior?.depth ?? 2.4 },
      light: { value: 1 },
      floorLight: worldLightUniforms.floorLight,
      roofLight: worldLightUniforms.roofLight,
      walkMap: worldUniforms.walkMap,
      walkRange: worldUniforms.walkRange,
      kindMap: worldUniforms.kindMap,
      wetMap: worldUniforms.wetMap,
      kindMask: { value: mask },
      fogMap: worldUniforms.fogMap,
      mapSize: worldUniforms.mapSize,
      holes: worldUniforms.holes,
      holeColors: worldUniforms.holeColors,
      holeCount: worldUniforms.holeCount,
      holeBox: worldUniforms.holeBox,
    },
    vertexShader: kitVert,
    fragmentShader: kitFrag,
    side: o.side ?? THREE.FrontSide,
  });
}

const kitOutlineVert = /* glsl */ `
  attribute vec3 outlineNormal;
  uniform float widthPx;
  uniform vec2 resolution;
  varying vec3 vW;
  varying float vDepth;
  void main() {
    mat4 m = modelMatrix;
    #ifdef USE_INSTANCING
      m = modelMatrix * instanceMatrix;
    #endif
    vec4 w = m * vec4(position, 1.0);
    vW = w.xyz;
    vec4 eye = viewMatrix*w;
    vDepth = -eye.z;
    vec4 clip = projectionMatrix * eye;
    vec3 nv = normalize(mat3(viewMatrix) * (mat3(m) * outlineNormal));
    vec2 nc = (projectionMatrix * vec4(nv, 0.0)).xy;
    float l = length(nc);
    if (l > 1e-5) clip.xy += (nc / l) * widthPx * 2.0 / resolution * clip.w;
    gl_Position = clip;
  }
`;

const kitOutlineFrag = /* glsl */ `
  uniform vec3 inkColor;
  uniform sampler2D walkMap;
  uniform float walkRange;
  uniform vec2 mapSize;
  varying vec3 vW;
  varying float vDepth;
  #ifdef HOLES
    ${HOLE_PARS}
    ${CORE_CUTAWAY}
  #endif
  void main() {
    #if CLIP == 3
      float d = (texture2D(walkMap, vW.xz / mapSize).r * 2.0 - 1.0) * walkRange;
      if (d < ${(CLIP.wallMin - 0.12).toFixed(3)}) discard;
    #endif
    vec3 col = inkColor;
    #ifdef HOLES
      if (cameraPosition.y >= 0.0 && vW.y >= 0.10) col = applyStructureXray(col, vDepth);
    #endif
    gl_FragColor = vec4(col, 1.0);
    #include <colorspace_fragment>
  }
`;

export function createKitOutlineMaterial(clip: KitClip, holes = false): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({
    defines: { CLIP: CLIP_CODE[clip], ...(holes ? { HOLES: 1, CORE_CUTAWAY: 1 } : {}) },
    transparent: false,
    depthWrite: true,
    uniforms: {
      ...outlineUniforms,
      ...worldUniforms,
      ...coreUniforms,
    },
    vertexShader: kitOutlineVert,
    fragmentShader: kitOutlineFrag,
    side: THREE.BackSide,
    polygonOffset: true,
    polygonOffsetFactor: 1,
    polygonOffsetUnits: 1,
  });
}
