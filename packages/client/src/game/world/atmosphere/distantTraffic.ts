import * as THREE from "three";
import type { MapData } from "@cyberlane/protocol";
import { hash } from "./hash.ts";

/** Distant lower-city traffic light-streams & background alley hover-drones (1 instanced draw call). */
export function buildDistantTraffic(map: MapData): {
  mesh: THREE.InstancedMesh;
  uniforms: { uTime: { value: number } };
  dispose(): void;
} {
  interface Stream {
    x0: number;
    y: number;
    z: number;
    span: number;
    speed: number;
    dir: number;
    r: number;
    g: number;
    b: number;
    len: number;
    phase: number;
  }
  const streams: Stream[] = [];
  // Lower-city viaduct traffic lanes far below the southern & northern edges (y = -3.2..-8.5 m)
  // AND distant hover-drones drifting across the deep north central alley of District!
  const addLane = (xCenter: number, span: number, y: number, z: number, count: number, dir: number, warm: boolean, seedOff: number) => {
    for (let i = 0; i < count; i++) {
      const s = hash(seedOff + i * 13.7);
      streams.push({
        x0: xCenter - span * 0.5,
        y: y + (hash(seedOff + i * 5.3) - 0.5) * 1.1,
        z: z + (hash(seedOff + i * 9.1) - 0.5) * 1.8,
        span,
        speed: 4.5 + s * 6.5,
        dir,
        r: warm ? 1.0 : 0.32,
        g: warm ? 0.68 : 0.84,
        b: warm ? 0.24 : 1.0,
        len: 1.4 + s * 1.8,
        phase: hash(seedOff + i * 19.3),
      });
    }
  };
  // Southern canyon below bottom lane (visible peeking past south railing at lower corners!)
  addLane(map.width * 0.5, map.width * 0.9, -2.6, map.height - 15.5, 18, 1, true, 10);
  addLane(map.width * 0.5, map.width * 0.9, -4.4, map.height - 13.2, 16, -1, false, 40);
  addLane(map.width * 0.5, map.width * 0.9, -6.2, map.height + 4.5, 22, 1, true, 70);
  addLane(map.width * 0.5, map.width * 0.9, -8.0, map.height + 9.0, 20, -1, false, 110);
  // Northern horizon abyss & deep north alleys
  addLane(map.width * 0.5, map.width * 0.9, -5.5, -6.0, 18, 1, false, 150);
  addLane(map.width * 0.5, map.width * 0.9, -3.8, -11.5, 18, -1, true, 190);
  // Distant glowing delivery drones gliding high across District's central north alley (y = 3.2..5.4, z = 104..111)
  if (map.id === "district") {
    addLane(120, 28, 3.1, 107.5, 5, 1, false, 230);
    addLane(120, 28, 4.2, 105.0, 4, -1, true, 260);
  }

  const baseGeo = new THREE.PlaneGeometry(1, 1).rotateX(-Math.PI * 0.5);
  const geo = new THREE.InstancedBufferGeometry();
  geo.index = baseGeo.index;
  geo.attributes.position = baseGeo.attributes.position;
  geo.attributes.uv = baseGeo.attributes.uv;
  baseGeo.dispose();

  const n = streams.length;
  const iA = new Float32Array(n * 4); // x0, y, z, span
  const iB = new Float32Array(n * 4); // speed, dir, len, phase
  const iC = new Float32Array(n * 3); // r, g, b
  for (let i = 0; i < n; i++) {
    const s = streams[i];
    iA.set([s.x0, s.y, s.z, s.span], i * 4);
    iB.set([s.speed, s.dir, s.len, s.phase], i * 4);
    iC.set([s.r, s.g, s.b], i * 3);
  }
  geo.setAttribute("iA", new THREE.InstancedBufferAttribute(iA, 4));
  geo.setAttribute("iB", new THREE.InstancedBufferAttribute(iB, 4));
  geo.setAttribute("iC", new THREE.InstancedBufferAttribute(iC, 3));
  geo.instanceCount = n;

  const uniforms = { uTime: { value: 0 } };
  const mat = new THREE.ShaderMaterial({
    uniforms,
    transparent: true,
    depthWrite: false,
    blending: THREE.AdditiveBlending,
    side: THREE.DoubleSide,
    vertexShader: /* glsl */ `
      attribute vec4 iA;
      attribute vec4 iB;
      attribute vec3 iC;
      uniform float uTime;
      varying vec2 vUv;
      varying vec3 vCol;
      varying float vDir;
      void main() {
        vUv = uv;
        vCol = iC;
        vDir = iB.y;
        float t = fract(iB.w + uTime * (iB.x / max(iA.w, 1.0)) * iB.y);
        float cx = iA.x + t * iA.w;
        vec3 wp = vec3(cx + position.x * iB.z, iA.y, iA.z + position.z * 0.24);
        gl_Position = projectionMatrix * viewMatrix * vec4(wp, 1.0);
      }
    `,
    fragmentShader: /* glsl */ `
      varying vec2 vUv;
      varying vec3 vCol;
      varying float vDir;
      void main() {
        float u = vDir > 0.0 ? vUv.x : (1.0 - vUv.x);
        float ahead = (u - 0.88) * 10.0;
        float off = vUv.y - 0.5;
        float head = exp(-ahead * ahead) * exp(-off * off * 20.25);
        float tail = smoothstep(0.0, 0.88, u) * (1.0 - smoothstep(0.88, 1.0, u)) * exp(-off * off * 27.04);
        float a = head * 1.15 + tail * 0.55;
        if (a < 0.01) discard;
        vec3 col = mix(vCol, vec3(1.0, 0.98, 0.94), head * 0.65);
        gl_FragColor = vec4(col * a * 1.4, a);
        #include <colorspace_fragment>
      }
    `,
  });

  const mesh = new THREE.InstancedMesh(geo, mat, n);
  mesh.frustumCulled = false;
  mesh.renderOrder = 4;
  return {
    mesh,
    uniforms,
    dispose() {
      geo.dispose();
      mat.dispose();
    },
  };
}
