import * as THREE from "three";
import { OPTICS_LAYER } from "../../render/streetOptics.ts";
import type { Placement } from "../placements.ts";
import { SIGN_GLOW_RGB } from "../windowReflections.ts";
import { hash } from "./hash.ts";

/** Subtle animated holographic light-aura ribbons floating cleanly on neon brand marquees (reflected in road mirror!). */
export function buildHoloAuras(signs: readonly Placement[]): {
  mesh: THREE.InstancedMesh | null;
  uniforms: { uTime: { value: number } };
  dispose(): void;
} {
  const uniforms = { uTime: { value: 0 } };
  // Keep holographic sign aura strictly to compact freestanding signs (never fogging glazed hero storefront interiors!).
  const elig = signs.filter(s => s.part.startsWith("sign_") && SIGN_GLOW_RGB[s.part]);
  if (elig.length === 0) return { mesh: null, uniforms, dispose() {} };

  const baseGeo = new THREE.PlaneGeometry(1, 1);
  const geo = new THREE.InstancedBufferGeometry();
  geo.index = baseGeo.index;
  geo.attributes.position = baseGeo.attributes.position;
  geo.attributes.uv = baseGeo.attributes.uv;
  baseGeo.dispose();

  const n = elig.length;
  const iPos = new Float32Array(n * 4); // x, y, z, yaw
  const iDim = new Float32Array(n * 3); // w, h, seed
  const iCol = new Float32Array(n * 3); // r, g, b
  for (let i = 0; i < elig.length; i++) {
    const s = elig[i];
    const blade = s.part.startsWith("sign_blade_");
    const isHero = s.part === "hero_bao_front" || s.part === "hero_sirene_front" || s.part === "hero_overvolt_kiosk";
    const rgb = s.part === "hero_bao_front" ? [255, 162, 42]
      : s.part === "hero_sirene_front" ? [42, 186, 255]
      : s.part === "hero_overvolt_kiosk" ? [32, 212, 255]
      : (SIGN_GLOW_RGB[s.part] ?? [46, 200, 255]);
    const nx = Math.sin(s.yaw);
    const nz = Math.cos(s.yaw);
    const w = (s.part === "hero_bao_front" || s.part === "hero_sirene_front" ? 5.8 : s.part === "hero_overvolt_kiosk" ? 2.8 : blade ? 1.15 : 2.95) * s.sx;
    const h = (isHero ? 2.35 : blade ? 2.55 : 1.55) * s.sy;
    const outDist = isHero ? 1.12 * s.sz : 0.14;
    iPos.set([s.x + nx * outDist, s.elev + h * 0.50, s.y + nz * outDist, s.yaw], i * 4);
    iDim.set([w, h, hash(s.x * 1.7 + s.y * 2.3)], i * 3);
    iCol.set([rgb[0] / 255, rgb[1] / 255, rgb[2] / 255], i * 3);
  }
  geo.setAttribute("iPos", new THREE.InstancedBufferAttribute(iPos, 4));
  geo.setAttribute("iDim", new THREE.InstancedBufferAttribute(iDim, 3));
  geo.setAttribute("iCol", new THREE.InstancedBufferAttribute(iCol, 3));
  geo.instanceCount = n;

  const mat = new THREE.ShaderMaterial({
    uniforms,
    transparent: true,
    depthWrite: false,
    blending: THREE.AdditiveBlending,
    side: THREE.DoubleSide,
    vertexShader: /* glsl */ `
      attribute vec4 iPos;
      attribute vec3 iDim;
      attribute vec3 iCol;
      varying vec2 vUv;
      varying vec3 vCol;
      varying float vSeed;
      void main() {
        vUv = uv;
        vCol = iCol;
        vSeed = iDim.z;
        float c = cos(iPos.w), s = sin(iPos.w);
        vec3 local = vec3(position.x * iDim.x, position.y * iDim.y, 0.0);
        vec3 wp = vec3(iPos.x + local.x * c + local.z * s, iPos.y + local.y, iPos.z - local.x * s + local.z * c);
        gl_Position = projectionMatrix * viewMatrix * vec4(wp, 1.0);
      }
    `,
    fragmentShader: /* glsl */ `
      uniform float uTime;
      varying vec2 vUv;
      varying vec3 vCol;
      varying float vSeed;
      void main() {
        vec2 p = (vUv - 0.5) * 2.0;
        float glow = exp(-dot(p * vec2(1.25, 1.15), p * vec2(1.25, 1.15)) * 2.6);
        float scan = 0.88 + 0.12 * sin(vUv.y * 36.0 - uTime * 5.2 + vSeed * 10.0);
        float pulse = 0.92 + 0.08 * sin(uTime * 2.1 + vSeed * 6.283);
        bool inMirror = cameraPosition.y < 0.0;
        // Strong luminous reflection signature in mirrorMap (feeds crisp vertical columns down the middle of the lane),
        // restrained subtle atmospheric glow in eye camera so alley silhouettes stay crisp!
        float a = glow * scan * pulse * (inMirror ? 0.80 : 0.13);
        if (a < 0.004) discard;
        gl_FragColor = vec4(vCol * a * (inMirror ? 2.18 : 1.15), inMirror ? 1.0 : a);
        #include <colorspace_fragment>
      }
    `,
  });

  const mesh = new THREE.InstancedMesh(geo, mat, n);
  mesh.layers.enable(OPTICS_LAYER);
  mesh.frustumCulled = false;
  mesh.renderOrder = 5;
  return {
    mesh,
    uniforms,
    dispose() {
      geo.dispose();
      mat.dispose();
    },
  };
}
