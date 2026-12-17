import * as THREE from "three";
import { coreUniforms } from "../vfxCoreOcclusion.ts";
import { CORE_CUTAWAY } from "../vfxCoreShader.ts";
import { ACTOR_RIM_GLSL, actorRimDefines, actorRimUniforms } from "../render/actorRim.ts";
import { outlineUniforms } from "../toon.ts";
import { FOG_GLSL, worldUniforms, TOON_PARS, HOLE_PARS, toonUniforms } from "./shaderCommon.ts";
import { MATERIAL_PARS, materialUniforms } from "./materialLayer.ts";
import { CEL_SHADOW_GLSL, celShadowUniforms } from "../render/celShadow.ts";

const structVert = /* glsl */ `
  #include <common>
  #include <skinning_pars_vertex>
  attribute vec3 toonNormal;
  varying vec2 vUv;
  varying vec3 vNormalW;
  varying vec3 vW;
  varying float vDepth;
  void main() {
    vUv = uv;
    vec3 objectNormal = toonNormal;
    #include <skinbase_vertex>
    #include <skinnormal_vertex>
    #include <begin_vertex>
    #include <skinning_vertex>
    vec4 wp = modelMatrix * vec4(transformed, 1.0);
    vW = wp.xyz;
    vNormalW = mat3(modelMatrix) * objectNormal;
    vec4 mv = viewMatrix * wp;
    vDepth = -mv.z;
    gl_Position = projectionMatrix * mv;
  }
`;

// The light mask: R 255 team light, R 128 core light (corePower), G sequenced light lit while B <= level.
const structFrag = /* glsl */ `
  uniform sampler2D baseMap;
  uniform sampler2D ledMap;
  uniform vec3 teamColor;
  uniform float ledCore;
  uniform float ledPower;
  uniform float seqPower;
  uniform float corePower;
  uniform float level;
  varying vec2 vUv;
  varying vec3 vNormalW;
  varying vec3 vW;
  varying float vDepth;
  ${FOG_GLSL}
  ${TOON_PARS}
  ${MATERIAL_PARS}
  ${CEL_SHADOW_GLSL}
  ${ACTOR_RIM_GLSL}
  ${HOLE_PARS}
  ${CORE_CUTAWAY}
  void main() {
    ACTOR_DISTANCE_OUT
    vec3 base = texture2D(baseMap, vUv).rgb;
    vec3 m = texture2D(ledMap, vUv).rgb;
    vec3 viewDir = normalize(cameraPosition - vW);
    float castLit = celShadow(vW, normalize(vNormalW) * (gl_FrontFacing ? 1.0 : -1.0), lightDir);
    vec3 col = materialShade(deriveSurface(base), vNormalW, viewDir, teamColor, castLit);
    vec3 glass = mix(col, vec3(0.07, 0.07, 0.10), 0.82);
    float on = step(m.b, level + 0.002);
    float stat = smoothstep(0.62, 0.8, m.r);
    float coreM = smoothstep(0.2, 0.4, m.r) * (1.0 - stat);
    float seq = smoothstep(0.25, 0.6, m.g);
    float ledHot = smoothstep(0.85, 1.0, max(m.r, m.g));
    vec3 ledCol = materialGlow(mix(teamColor, vec3(1.0), ledCore * ledHot), vNormalW * (gl_FrontFacing ? 1.0 : -1.0), ledHot);
    col = mix(col, mix(glass, ledCol, ledPower), stat);
    col = mix(col, mix(glass, ledCol, corePower), coreM);
    col = mix(col, mix(glass, ledCol, seqPower * on), seq);
    if (cameraPosition.y < 0.0) {
      // Planar mirror pass: never smear bright white armor across ground stencils/nameplates;
      // reflect only compact, subdued team-LED glints near the structure's foot.
      float ledMask = max(stat * ledPower, max(coreM * corePower, seq * seqPower * on));
      float hFade = 1.0 - smoothstep(1.4, 2.8, vW.y);
      if (ledMask < 0.15 || hFade < 0.05) discard;
      gl_FragColor = vec4(applyFog(teamColor * ledMask * hFade * 0.55, vW.xz), 1.0);
      #include <colorspace_fragment>
      return;
    }
    col += base * actorStreetLight(vW) * 0.6 + actorRimLight(lightDir, base, col, vW) * 0.8;
    col = applyStructureXray(col, vDepth);
    gl_FragColor = vec4(applyFog(col, vW.xz), 1.0);
    #include <colorspace_fragment>
  }
`;

export function createStructMaterial(base: THREE.Texture, led: THREE.Texture, team: THREE.Color, _core = false): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({
    defines: { CORE_CUTAWAY: 1, ...actorRimDefines() },
    uniforms: {
      ...toonUniforms(),
      ...materialUniforms,
      ...celShadowUniforms,
      ...actorRimUniforms,
      ...coreUniforms,
      baseMap: { value: base },
      ledMap: { value: led },
      teamColor: { value: team.clone() },
      ledCore: { value: 0.25 },
      ledPower: { value: 1 },
      seqPower: { value: 1 },
      corePower: { value: 1 },
      level: { value: 1 },
      fogMap: worldUniforms.fogMap,
      mapSize: worldUniforms.mapSize,
      holes: worldUniforms.holes,
      holeColors: worldUniforms.holeColors,
      holeCount: worldUniforms.holeCount,
      holeBox: worldUniforms.holeBox,
      holesOn: worldUniforms.holesOn,
    },
    vertexShader: structVert,
    fragmentShader: structFrag,
    // Armour plates are open shells once they come off.
    side: THREE.DoubleSide,
  });
}

const structOutlineVert = /* glsl */ `
  #include <common>
  #include <skinning_pars_vertex>
  attribute vec3 outlineNormal;
  uniform float widthPx;
  uniform vec2 resolution;
  varying float vDepth;
  void main() {
    vec3 objectNormal = outlineNormal;
    #include <skinbase_vertex>
    #include <skinnormal_vertex>
    #include <begin_vertex>
    #include <skinning_vertex>
    vec4 mv = modelViewMatrix * vec4(transformed, 1.0);
    vDepth = -mv.z;
    vec4 clip = projectionMatrix * mv;
    vec3 nv = normalize(normalMatrix * objectNormal);
    vec2 nc = (projectionMatrix * vec4(nv, 0.0)).xy;
    float l = length(nc);
    if (l > 1e-5) clip.xy += (nc / l) * widthPx * 2.0 / resolution * clip.w;
    gl_Position = clip;
  }
`;

const structOutlineFrag = /* glsl */ `
  uniform vec3 inkColor;
  varying float vDepth;
  ${HOLE_PARS}
  ${CORE_CUTAWAY}
  void main() {
    vec3 col = applyStructureXray(inkColor, vDepth);
    gl_FragColor = vec4(col, 1.0);
    #include <colorspace_fragment>
  }
`;

export function createStructOutlineMaterial(_core = false): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({
    defines: { CORE_CUTAWAY: 1 },
    uniforms: {
      ...outlineUniforms,
      ...coreUniforms,
      holes: worldUniforms.holes,
      holeColors: worldUniforms.holeColors,
      holeCount: worldUniforms.holeCount,
      holeBox: worldUniforms.holeBox,
      holesOn: worldUniforms.holesOn,
    },
    vertexShader: structOutlineVert,
    fragmentShader: structOutlineFrag,
    side: THREE.BackSide,
    polygonOffset: true,
    polygonOffsetFactor: 1,
    polygonOffsetUnits: 1,
  });
}
