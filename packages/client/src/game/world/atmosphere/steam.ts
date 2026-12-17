// Steam from grates and vents: every vent breathes a string of wisps that leave its slots narrow, rise, widen, drift
// with the wind and tear apart. Each wisp is a camera-facing card taller than wide whose edge is eaten by a drifting
// noise, so the column is ragged and translucent and no card reads as a ball or cuts a seam into a wall.
import * as THREE from "three";
import { hash } from "./hash.ts";

export interface SteamVent {
  x: number;
  z: number;
  /** Radius of the opening in metres: puffs start anywhere inside it. */
  spread: number;
  /** Height the steam reaches before it has thinned out. */
  rise: number;
  r: number;
  g: number;
  b: number;
}

export function buildSteam(vents: readonly SteamVent[], puffsPerVent: number): {
  mesh: THREE.Mesh | null;
  uniforms: { uTime: { value: number } };
  dispose(): void;
} {
  const uniforms = { uTime: { value: 0 } };
  if (vents.length === 0) return { mesh: null, uniforms, dispose() {} };
  const n = vents.length * puffsPerVent;
  const origin = new Float32Array(n * 4); // x, z, spread, rise
  const tint = new Float32Array(n * 3);
  const seed = new Float32Array(n * 2); // phase, variation
  vents.forEach((v, k) => {
    for (let p = 0; p < puffsPerVent; p++) {
      const i = k * puffsPerVent + p;
      origin.set([v.x, v.z, v.spread, v.rise], i * 4);
      tint.set([v.r, v.g, v.b], i * 3);
      seed.set([(p + hash(i * 3.7)) / puffsPerVent, hash(i * 9.1 + k)], i * 2);
    }
  });
  const quad = new THREE.PlaneGeometry(1, 1);
  const geo = new THREE.InstancedBufferGeometry();
  geo.index = quad.index;
  geo.attributes.position = quad.attributes.position;
  geo.attributes.uv = quad.attributes.uv;
  quad.dispose();
  geo.setAttribute("iOrigin", new THREE.InstancedBufferAttribute(origin, 4));
  geo.setAttribute("iTint", new THREE.InstancedBufferAttribute(tint, 3));
  geo.setAttribute("iSeed", new THREE.InstancedBufferAttribute(seed, 2));
  geo.instanceCount = n;

  const mat = new THREE.ShaderMaterial({
    uniforms,
    transparent: true,
    depthWrite: false,
    vertexShader: /* glsl */ `
      attribute vec4 iOrigin;
      attribute vec3 iTint;
      attribute vec2 iSeed;
      uniform float uTime;
      varying vec2 vP;
      varying vec3 vTint;
      varying float vAge;
      varying float vTurn;
      varying float vSeed;
      void main() {
        float age = fract(uTime * (0.11 + 0.05 * iSeed.y) + iSeed.x);
        float angle = iSeed.y * 6.2831853;
        float radius = 0.1 + (0.5 + 0.45 * iSeed.y) * age;
        vec3 centre = vec3(iOrigin.x, 0.0, iOrigin.y);
        // The slots of a grate lie side by side along x: the wisps leave from anywhere along them.
        centre.xz += vec2(cos(angle) * iOrigin.z, sin(angle) * iOrigin.z * 0.35) * iSeed.y;
        // The wind bends the column: the higher a wisp, the further it has been carried.
        centre.xz += vec2(0.95, 0.22) * age * age * (0.9 + iSeed.y);
        centre.x += sin(uTime * 0.7 + iSeed.x * 12.0) * 0.12 * age;
        // A wisp never dips into the ground: its lower edge stays on it.
        centre.y = max(0.05 + iOrigin.w * age, radius * 1.2);
        vec3 right = vec3(viewMatrix[0][0], viewMatrix[1][0], viewMatrix[2][0]);
        vec3 up = vec3(viewMatrix[0][1], viewMatrix[1][1], viewMatrix[2][1]);
        vP = position.xy * 2.0;
        vTint = iTint;
        vAge = age;
        vTurn = angle + uTime * (0.12 + 0.2 * iSeed.y);
        vSeed = iSeed.y * 37.0 + iSeed.x * 11.0;
        gl_Position = projectionMatrix * viewMatrix * vec4(centre + (right * position.x + up * position.y * 1.3) * radius * 2.0, 1.0);
      }
    `,
    fragmentShader: /* glsl */ `
      uniform float uTime;
      varying vec2 vP;
      varying vec3 vTint;
      varying float vAge;
      varying float vTurn;
      varying float vSeed;
      float wispHash(vec2 p) {
        p = fract(p * vec2(123.34, 456.21));
        p += dot(p, p + 45.32);
        return fract(p.x * p.y);
      }
      float wispNoise(vec2 p) {
        vec2 i = floor(p), f = fract(p);
        f = f * f * (3.0 - 2.0 * f);
        return mix(mix(wispHash(i), wispHash(i + vec2(1.0, 0.0)), f.x), mix(wispHash(i + vec2(0.0, 1.0)), wispHash(i + vec2(1.0)), f.x), f.y);
      }
      void main() {
        float r2 = dot(vP, vP);
        if (r2 > 1.0) discard;
        // The noise climbs through the card faster than the card rises: the wisp's shape keeps changing.
        vec2 q = vP * vec2(1.6, 1.1) + vec2(vSeed, vSeed * 0.7 - uTime * 0.35);
        float torn = wispNoise(q * 1.7) * 0.6 + wispNoise(q * 4.3 + vTurn) * 0.4;
        float body = (1.0 - r2) * (1.0 - r2);
        float cut = mix(0.3, 0.62, vAge);
        float wisp = body * smoothstep(cut - 0.18, cut + 0.22, torn * (0.55 + 0.6 * body));
        float life = smoothstep(0.0, 0.1, vAge) * (1.0 - vAge) * (1.0 - vAge);
        float a = wisp * life * 0.26;
        if (a < 0.004) discard;
        // Lit from below by the street: warm or cool near the ground, grey-blue as it rises.
        vec3 col = mix(vTint * 0.22 + vec3(0.16, 0.19, 0.24), vec3(0.20, 0.25, 0.33), smoothstep(0.1, 0.8, vAge));
        gl_FragColor = vec4(col, a);
        #include <colorspace_fragment>
      }
    `,
  });
  const mesh = new THREE.Mesh(geo, mat);
  mesh.frustumCulled = false;
  mesh.renderOrder = 6;
  return {
    mesh,
    uniforms,
    dispose() {
      geo.dispose();
      mat.dispose();
    },
  };
}
