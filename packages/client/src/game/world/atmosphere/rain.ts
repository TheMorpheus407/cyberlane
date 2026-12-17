// Rain that reads at the game's camera: slanted streaks falling through a box around the camera's focus, and the
// splashes where drops land (a spark and a small ring on the ground). Both are fixed to the world: the box wraps
// around the focus, so the rain does not travel with the camera.
import * as THREE from "three";
import { worldUniforms } from "../shaderCommon.ts";
import { hash } from "./hash.ts";

const BOX = { x: 46, y: 18, z: 32 } as const;

const WRAP = /* glsl */ `
  uniform sampler2D lightMap;
  uniform vec2 mapSize;
  // What the street's lamps and windows throw on the ground below a drop: rain shows where there is light.
  vec3 streetLight(vec2 xz) {
    vec3 l = texture2D(lightMap, xz / mapSize).rgb;
    return l / (vec3(1.0) + l);
  }
  uniform vec3 uFocus;
  // A world position repeated every \`size\` metres, the copy nearest to the focus.
  float wrapNear(float world, float focus, float size) {
    return focus + mod(world - focus + size * 0.5, size) - size * 0.5;
  }
`;

function instanced(attribute: string, values: Float32Array, itemSize: number, flat: boolean): THREE.InstancedBufferGeometry {
  const quad = new THREE.PlaneGeometry(1, 1);
  if (flat) quad.rotateX(-Math.PI / 2);
  const geo = new THREE.InstancedBufferGeometry();
  geo.index = quad.index;
  geo.attributes.position = quad.attributes.position;
  geo.attributes.uv = quad.attributes.uv;
  quad.dispose();
  geo.setAttribute(attribute, new THREE.InstancedBufferAttribute(values, itemSize));
  geo.instanceCount = values.length / itemSize;
  return geo;
}

function streaks(count: number, uniforms: Record<string, THREE.IUniform>): THREE.Mesh {
  const drops = new Float32Array(count * 4);
  for (let i = 0; i < count; i++) {
    drops.set([hash(i * 3.1 + 1) * BOX.x, hash(i * 5.7 + 2) * BOX.y, hash(i * 7.3 + 3) * BOX.z, 0.72 + hash(i * 11.9 + 4) * 0.56], i * 4);
  }
  const mat = new THREE.ShaderMaterial({
    uniforms,
    transparent: true,
    depthWrite: false,
    blending: THREE.AdditiveBlending,
    side: THREE.DoubleSide,
    vertexShader: /* glsl */ `
      attribute vec4 iRain;
      uniform float uTime;
      ${WRAP}
      varying vec2 vUv;
      varying vec3 vLight;
      varying float vFade;
      void main() {
        vUv = uv;
        float h = mod(iRain.y - uTime * 15.5 * iRain.w, ${BOX.y.toFixed(1)});
        // The wind carries a drop sideways as it falls.
        float drift = (${BOX.y.toFixed(1)} - h) * 0.14;
        vec3 centre = vec3(wrapNear(iRain.x + drift, uFocus.x, ${BOX.x.toFixed(1)}), 0.35 + h, wrapNear(iRain.z, uFocus.z, ${BOX.z.toFixed(1)}));
        vec3 fall = normalize(vec3(0.15, -1.0, 0.04));
        vec3 side = normalize(cross(fall, normalize(cameraPosition - centre)));
        float width = 0.018 + 0.012 * iRain.w;
        float len = 0.95 + 0.7 * iRain.w;
        vLight = streetLight(centre.xz);
        vFade = smoothstep(0.35, 2.2, h) * (1.0 - smoothstep(14.5, ${BOX.y.toFixed(1)}, h));
        gl_Position = projectionMatrix * viewMatrix * vec4(centre + side * (position.x * width) + fall * (position.y * len), 1.0);
      }
    `,
    fragmentShader: /* glsl */ `
      varying vec2 vUv;
      varying vec3 vLight;
      varying float vFade;
      void main() {
        float across = 1.0 - smoothstep(0.0, 0.5, abs(vUv.x - 0.5));
        float along = smoothstep(0.0, 0.22, vUv.y) * (1.0 - smoothstep(0.45, 1.0, vUv.y));
        float lit = max(vLight.r, max(vLight.g, vLight.b));
        float a = across * across * along * vFade * (0.2 + 0.62 * lit);
        if (a < 0.004) discard;
        vec3 col = mix(vec3(0.56, 0.78, 1.0), vLight / max(lit, 1e-3), smoothstep(0.04, 0.3, lit) * 0.85);
        gl_FragColor = vec4(col * a, a);
        #include <colorspace_fragment>
      }
    `,
  });
  const mesh = new THREE.Mesh(instanced("iRain", drops, 4, false), mat);
  mesh.frustumCulled = false;
  mesh.renderOrder = 7;
  return mesh;
}

function splashes(count: number, uniforms: Record<string, THREE.IUniform>): THREE.Mesh {
  const seeds = new Float32Array(count * 2);
  for (let i = 0; i < count; i++) seeds.set([hash(i * 2.3 + 9), hash(i * 4.9 + 5)], i * 2);
  const mat = new THREE.ShaderMaterial({
    uniforms,
    transparent: true,
    depthWrite: false,
    blending: THREE.AdditiveBlending,
    vertexShader: /* glsl */ `
      attribute vec2 iSeed;
      uniform float uTime;
      ${WRAP}
      varying vec2 vP;
      varying float vAge;
      varying vec3 vLit;
      float rnd(vec2 p) {
        p = fract(p * vec2(123.34, 456.21));
        p += dot(p, p + 45.32);
        return fract(p.x * p.y);
      }
      void main() {
        // Every drop lands, lives for a third of a second and lands again somewhere else.
        float clock = uTime * (2.6 + iSeed.x) + iSeed.y * 17.0;
        float landing = floor(clock);
        vAge = fract(clock);
        vec2 at = vec2(rnd(vec2(iSeed.x * 91.0, landing)), rnd(vec2(landing, iSeed.y * 57.0))) * vec2(${BOX.x.toFixed(1)}, ${BOX.z.toFixed(1)});
        vP = position.xz * 2.0;
        vec2 landed = vec2(wrapNear(at.x, uFocus.x, ${BOX.x.toFixed(1)}), wrapNear(at.y, uFocus.z, ${BOX.z.toFixed(1)}));
        vec3 light = streetLight(landed);
        float lit = max(light.r, max(light.g, light.b));
        vLit = mix(vec3(0.56, 0.78, 1.0), light / max(lit, 1e-3), smoothstep(0.04, 0.3, lit) * 0.85) * (0.3 + 1.1 * lit);
        vec3 world = vec3(wrapNear(at.x, uFocus.x, ${BOX.x.toFixed(1)}) + position.x * 0.5, 0.03, wrapNear(at.y, uFocus.z, ${BOX.z.toFixed(1)}) + position.z * 0.5);
        gl_Position = projectionMatrix * viewMatrix * vec4(world, 1.0);
      }
    `,
    fragmentShader: /* glsl */ `
      varying vec2 vP;
      varying float vAge;
      varying vec3 vLit;
      void main() {
        float r = length(vP);
        float spark = exp(-r * r * 90.0) * (1.0 - smoothstep(0.0, 0.3, vAge));
        float off = r - (0.12 + 0.8 * vAge);
        float ring = exp(-off * off * 420.0) * (1.0 - vAge) * (1.0 - vAge);
        float a = spark * 0.9 + ring * 0.5;
        if (a < 0.01) discard;
        gl_FragColor = vec4(vLit * a, a);
        #include <colorspace_fragment>
      }
    `,
  });
  const mesh = new THREE.Mesh(instanced("iSeed", seeds, 2, true), mat);
  mesh.frustumCulled = false;
  mesh.renderOrder = 3;
  return mesh;
}

export function buildRain(drops: number, landings: number, lightMap: THREE.Texture): {
  group: THREE.Group;
  uniforms: { uTime: { value: number }; uFocus: { value: THREE.Vector3 } };
  dispose(): void;
} {
  const uniforms = { uTime: { value: 0 }, uFocus: { value: new THREE.Vector3() }, lightMap: { value: lightMap }, mapSize: worldUniforms.mapSize };
  const group = new THREE.Group();
  const parts = [streaks(drops, uniforms), splashes(landings, uniforms)];
  group.add(...parts);
  return {
    group,
    uniforms,
    dispose() {
      for (const p of parts) {
        p.geometry.dispose();
        (p.material as THREE.Material).dispose();
      }
    },
  };
}
