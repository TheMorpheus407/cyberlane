import * as THREE from "three";
import { groundRingDepth } from "../structureModels.ts";
import { worldUniforms } from "./shaderCommon.ts";

/** Radius of the ring's line in metres at an Operative's normal size. */
export const RING_RADIUS = 0.8;

/**
 * The ring under an Operative, drawn as one quad: a thin line in the team colour around a faint wash of it (the
 * figure stands on its colour without the ring competing with the figure), and for the local Operative a raised
 * segmented outline. A signed distance in the shader: the line keeps its edge at every zoom. `conceal` (0 to 1)
 * breaks the line into dashes and dims the light it casts while the Operative is hidden from the enemy (spec v3
 * section 7, concealment).
 */
export function teamRingMaterial(color: number, own: boolean): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({
    uniforms: {
      walkMap: worldUniforms.walkMap, mapSize: worldUniforms.mapSize,
      color: { value: new THREE.Color(color) }, own: { value: own ? 1 : 0 }, conceal: { value: 0 },
    },
    transparent: true,
    ...groundRingDepth,
    vertexShader: /* glsl */ `
      varying vec2 groundXZ;
      varying vec2 vP;
      void main() {
        vP = position.xz;
        groundXZ=(modelMatrix*vec4(position,1.)).xz;
        gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
      }`,
    fragmentShader: /* glsl */ `
      uniform sampler2D walkMap;
      uniform vec2 mapSize;
      uniform vec3 color;
      uniform float own;
      uniform float conceal;
      varying vec2 groundXZ;
      varying vec2 vP;
      float band(float d, float w) { float px = max(fwidth(d), 1e-4); return 1.0 - smoothstep(w - px, w + px, abs(d)); }
      void main() {
        float r = length(vP);
        float line = band(r - 0.80, mix(0.045, 0.06, own));
        // Hidden: sixteen dashes, the gaps opening with the fade.
        float dash = smoothstep(0.30, 0.38, abs(fract(atan(vP.y, vP.x) * 2.5464791) - 0.5));
        line *= 1.0 - conceal * dash;
        // The ring lights the ground it encloses, most beside the line; the body's shadow lies in that light.
        float inside = 1.0 - smoothstep(0.74, 0.76, r);
        float wash = inside * mix(0.05, 0.2, smoothstep(0.2, 0.76, r)) * mix(1.0, 0.6, own);
        float halo = exp(-max(r - 0.8, 0.0) * 14.0) * step(0.8, r) * 0.3;
        float shade = (1.0 - smoothstep(0.1, 0.46, length(vP * vec2(1.0, 1.35)))) * 0.6;
        wash *= 1.0 - 0.7 * conceal;
        halo *= 1.0 - 0.8 * conceal;
        float a = max(max(line, wash), max(halo, shade));
        // Brighter than white where the line runs: the bloom draws a tight glow around it.
        vec3 col = color * mix(1.0, 1.75, line) * (1.0 - shade * (1.0 - line));
        if (own > 0.5) {
          float sectors = step(0.30, abs(cos(2.0 * atan(vP.y,vP.x))));
          float white = band(r - 0.98, 0.054) * sectors * (1.0 - 0.6 * conceal);
          col = mix(col, vec3(0.25, 1.0, 0.91), white * (1.0 - line));
          a = max(a, white);
        }
        // The raised bank has no floor receiver. The depth test covers the actual shape of each rail and roof.
        float edge = texture2D(walkMap, groundXZ / mapSize).r - 0.5;
        float pixel = max(fwidth(edge),.0001);
        a *= 1.-smoothstep(-pixel,pixel,edge);
        if (a < 0.004) discard;
        gl_FragColor = vec4(col, a);
        #include <colorspace_fragment>
      }`,
  });
}
