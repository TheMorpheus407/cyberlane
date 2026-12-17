import * as THREE from "three";
import { coreUniforms } from "../../vfxCoreOcclusion.ts";
import { CORE_CUTAWAY } from "../../vfxCoreShader.ts";
import { FOG_GLSL, HOLE_PARS, worldUniforms } from "../shaderCommon.ts";
import { cityLevels } from "../buildings/lowerCity.ts";
import { CELL_DEPTH, CELL_WIDTH, PITCH, type Plate } from "./layout.ts";
import { BASE_DROP_REACH, OVERLOOK_GLSL, overlookUniforms, type Overlook } from "../overlook.ts";

export function paintedMaterial(tile: Plate, animated: boolean, bases: readonly THREE.Vector3[] = [], overlook: Overlook | null = null): THREE.ShaderMaterial {
  const b0 = bases[0] ?? new THREE.Vector3(-9999, -9999, 0);
  const b1 = bases[1] ?? new THREE.Vector3(-9999, -9999, 0);
  const opening = overlookUniforms(overlook);
  return new THREE.ShaderMaterial({
    defines: { CORE_CUTAWAY: 1 },
    side: THREE.DoubleSide,
    transparent: false,
    depthWrite: true,
    uniforms: {
      ...worldUniforms, ...coreUniforms, centre: { value: new THREE.Vector2(tile.x, tile.z) },
      baseA: { value: b0.clone() }, baseB: { value: b1.clone() },
      paintMap: { value: null }, ready: { value: 0 }, seconds: { value: 0 },
      overlook: { value: new THREE.Vector4(...opening.overlook) }, overlookSlope: { value: opening.overlookSlope },
    },
    vertexShader: `
      attribute vec4 faceFrame;
      varying vec4 frame;
      varying vec3 world;
      varying float depth;
      void main() {
        frame = faceFrame;
        world = (modelMatrix * vec4(position,1.0)).xyz;
        vec4 mv = viewMatrix * vec4(world,1.0);
        depth = -mv.z;
        gl_Position = projectionMatrix * mv;
      }`,
    fragmentShader: `
      varying vec4 frame;
      varying vec3 world;
      varying float depth;
      uniform sampler2D paintMap, courtyardFinish, footwayFinish;
      uniform sampler2D walkMap, groundLight, shopSpill;
      uniform vec2 centre;
      uniform vec3 baseA, baseB;
      uniform float walkRange;
      uniform float seconds, ready;
      ${FOG_GLSL}
      ${HOLE_PARS}
      ${CORE_CUTAWAY}
      ${OVERLOOK_GLSL}
      bool inBaseOverlook(vec2 p, vec3 base, float side) {
        if (base.z <= 0.1) return false;
        vec2 rel = p - base.xy;
        float r = length(rel);
        if (r <= base.z + 0.45 || r > base.z + ${BASE_DROP_REACH.toFixed(1)}) return false;
        float outX = rel.x * side;
        float ang = atan(outX, -rel.y);
        // Open terrace drop-off strictly beyond the open base railing (24°..51° right of SHOP and 67°..93° left of SHOP)
        // so layered glowing skyline towers rise visibly into the upper-left corner while base_shop_bay (59°) stays grounded.
        return (ang > 0.42 && ang < 0.89) || (ang > 1.17 && ang < 1.62);
      }
      void main() {
        vec3 axisS = vec3(1.0,0.0,0.0);
        vec3 axisT = vec3(0.0,-${Math.cos(PITCH)},${Math.sin(PITCH)});
        vec2 metres = vec2(dot(world,axisS),dot(world,axisT));
        vec2 projected = metres / vec2(1.0,${Math.sin(PITCH)});
        vec2 uv = (projected-centre) / vec2(${CELL_WIDTH},${CELL_DEPTH}) + 0.5;
        if (min(uv.x,uv.y)<0.0 || max(uv.x,uv.y)>=1.0) discard;
        float curb = (texture2D(walkMap,world.xz/mapSize).r-0.5)*2.0*walkRange;
        if (world.y >= 0.0 && curb < 0.0) discard;
        if (world.y >= 0.0 && (inBaseOverlook(world.xz, baseA, -1.0) || inBaseOverlook(world.xz, baseB, 1.0) || inSouthOverlook(world.xz))) discard;
        vec3 c = vec3(0.035,0.053,0.087);
        float outside = length(max(max(-world.xz,world.xz-mapSize),0.0));
        if (frame.w < 0.5) {
          vec3 serviceRoad = texture2D(courtyardFinish,world.xz/9.7).rgb;
          c = serviceRoad*0.62 + vec3(0.009,0.012,0.022);
          if (world.y > ${cityLevels.gallery - 0.1}) {
            // The elevated shop walk shares paving with the city sidewalks; the lower road remains wet concrete.
            c = texture2D(footwayFinish,world.xz/4.3).rgb*0.86 + vec3(0.011,0.018,0.030);
            if (outside <= 0.0) {
              // The promenade under the bottom lane: wet paving that carries the light of the fronts that line it.
              vec3 lamps = texture2D(shopSpill,world.xz/mapSize).rgb;
              float damp = texture2D(courtyardFinish,world.zx/15.4 + 0.37).b;
              // The light shows the paving it falls on (joints, slabs, stains) and leaves a thin sheen on the wet; laid
              // over the paving as plain colour it made one large flat teal surface under a cyan sign.
              vec3 light = lamps/(vec3(1.0)+lamps*0.5)*(0.55+0.9*damp);
              c = c*0.5 + c*light*5.0 + light*0.06;
            }
          }
          if (ready > 0.5 && outside > 20.0) {
            vec4 matte = texture2D(paintMap,vec2(uv.x,1.0-uv.y));
            c = mix(c,matte.rgb,matte.a*smoothstep(20.0,32.0,outside));
          }
        } else {
          metres = world.xz;
          // Machine courts have larger expansion bays than the gallery pavement.
          vec2 courtUv = metres / 8.7;
          vec3 court = texture2D(courtyardFinish,courtUv).rgb;
          float damp = texture2D(courtyardFinish,metres.yx/15.4 + 0.37).b;
          vec3 walk = texture2D(footwayFinish,metres/4.3).rgb;
          vec3 paving = mix(walk,court * (0.86 + 1.4*damp),smoothstep(0.82,1.78,curb));
          vec3 contact = texture2D(groundLight,world.xz/mapSize).rgb;
          vec3 spill = texture2D(shopSpill,world.xz/mapSize).rgb;
          float standing = smoothstep(0.38, 0.62, damp);
          float sheen = 0.9 + 1.5 * standing;
          vec3 litSpill = pow(max(spill, vec3(0.0)), vec3(1.06)) * sheen;
          float spPeak = max(litSpill.r, max(litSpill.g, litSpill.b));
          litSpill = spPeak > 0.001 ? litSpill * (spPeak / (1.0 + spPeak * 0.42)) / spPeak : vec3(0.0);
          // Ground ambient paving with wall-contact AO while letting glowing storefronts warm the wet sidewalk honestly!
          c = paving * vec3(0.44, 0.50, 0.62) * mix(1.0, 0.7, standing) * mix(vec3(1.0), contact, 0.85)
            + litSpill * mix(vec3(1.0), contact, 0.18) + vec3(0.004, 0.011, 0.030) * standing;
        }
        float haze = smoothstep(1.0,18.0,outside)*smoothstep(19.0,62.0,depth);
        ${animated ? `if (outside>5.0 && world.y<0.0) {
          vec2 lane = vec2(mod(world.x+seconds*2.1,23.0)-11.5,mod(world.z+2.8,12.0)-6.0);
          float headlights = exp(-dot(lane*vec2(2.6,8.0),lane*vec2(2.6,8.0)));
          c += vec3(0.34,0.22,0.09)*headlights;
        }` : ""}
        if (cameraPosition.y < 0.0 && world.y < 0.0) discard;
        // Beyond the map's edge nothing is ever seen or unseen: the veil of the unseen would only flatten the lower
        // city's paving into one tone there.
        vec3 night = mix(mix(applyFog(c,world.xz),c,outside > 0.0 ? 0.9 : 0.46),c*0.58+vec3(0.026,0.047,0.093),haze);
        if (cameraPosition.y >= 0.0 && world.y >= 0.10) night = applyStructureXray(night, depth);
        // Deck slabs act as opaque occluders (alpha 0.25) in the planar mirror pass so light never peeks under sidewalks.
        gl_FragColor = vec4(night, cameraPosition.y < 0.0 ? 0.25 : 1.0);
        #include <colorspace_fragment>
      }`,
  });
}
