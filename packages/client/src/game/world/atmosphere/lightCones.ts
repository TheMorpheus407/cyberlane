import * as THREE from "three";

export interface LightConeSpec {
  x: number;
  y: number;
  z: number;
  height: number;
  radius: number;
  r: number;
  g: number;
  b: number;
  power: number;
  seed: number;
}

/** Soft camera-aligned additive volumetric streetlamp light cones with floating rain/dust motes (1 draw call). */
export function buildLightCones(specs: LightConeSpec[]): {
  mesh: THREE.InstancedMesh | null;
  uniforms: { uTime: { value: number } };
  dispose(): void;
} {
  const uniforms = { uTime: { value: 0 } };
  if (specs.length === 0) return { mesh: null, uniforms, dispose() {} };

  // Single vertical cylindrical-billboarded quad per lamp eliminates hard crossed-card seams completely!
  const baseGeo = new THREE.PlaneGeometry(2, 1, 1, 1);
  const geo = new THREE.InstancedBufferGeometry();
  geo.index = baseGeo.index;
  geo.attributes.position = baseGeo.attributes.position;
  geo.attributes.uv = baseGeo.attributes.uv;
  baseGeo.dispose();

  const n = specs.length;
  const iPos = new Float32Array(n * 4); // x, topY, z, height
  const iCol = new Float32Array(n * 4); // r, g, b, power
  const iMeta = new Float32Array(n * 2); // radius, seed
  for (let i = 0; i < n; i++) {
    const s = specs[i];
    iPos[i * 4 + 0] = s.x;
    iPos[i * 4 + 1] = s.y;
    iPos[i * 4 + 2] = s.z;
    iPos[i * 4 + 3] = s.height;
    iCol[i * 4 + 0] = s.r;
    iCol[i * 4 + 1] = s.g;
    iCol[i * 4 + 2] = s.b;
    iCol[i * 4 + 3] = s.power;
    iMeta[i * 2 + 0] = s.radius;
    iMeta[i * 2 + 1] = s.seed;
  }
  geo.setAttribute("iConePos", new THREE.InstancedBufferAttribute(iPos, 4));
  geo.setAttribute("iConeCol", new THREE.InstancedBufferAttribute(iCol, 4));
  geo.setAttribute("iConeMeta", new THREE.InstancedBufferAttribute(iMeta, 2));
  geo.instanceCount = n;

  const mat = new THREE.ShaderMaterial({
    uniforms,
    transparent: true,
    depthWrite: false,
    blending: THREE.AdditiveBlending,
    side: THREE.DoubleSide,
    vertexShader: /* glsl */ `
      attribute vec4 iConePos;
      attribute vec4 iConeCol;
      attribute vec2 iConeMeta;
      varying vec2 vUv;
      varying vec4 vCol;
      varying float vSeed;
      void main() {
        vUv = uv;
        vCol = iConeCol;
        vSeed = iConeMeta.y;
        float flare = mix(1.0, 0.24, uv.y);
        float rad = iConeMeta.x * flare;
        float y = iConePos.y - (1.0 - uv.y) * iConePos.w;
        vec3 axisPos = vec3(iConePos.x, y, iConePos.z);
        vec3 toCamXZ = cameraPosition - axisPos;
        toCamXZ.y = 0.0;
        vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), length(toCamXZ) > 1e-4 ? toCamXZ : vec3(0.0, 0.0, 1.0)));
        vec3 wp = axisPos + right * (position.x * rad);
        gl_Position = projectionMatrix * viewMatrix * vec4(wp, 1.0);
      }
    `,
    fragmentShader: /* glsl */ `
      uniform float uTime;
      varying vec2 vUv;
      varying vec4 vCol;
      varying float vSeed;
      void main() {
        float x = (vUv.x - 0.5) * 2.0;
        float edge = 1.0 - smoothstep(0.0, 1.0, abs(x));
        float radial = edge * edge * edge;
        float vertical = smoothstep(0.0, 0.34, vUv.y) * (0.20 + 0.80 * pow(max(vUv.y, 0.0), 1.65)) * (1.0 - smoothstep(0.95, 1.0, vUv.y));
        float halo = exp(-((vUv.y - 0.88) * (vUv.y - 0.88) * 28.0 + x * x * 7.5)) * edge * 0.82;
        // Subtle drifting rain/dust motes sparkling gently inside the lamp beam
        float d1 = sin(vUv.x * 28.0 + uTime * 1.4 + vSeed * 6.0) * sin(vUv.y * 24.0 + uTime * 3.6 + vSeed * 4.0);
        float d2 = sin(vUv.x * 43.0 - uTime * 2.0 + vSeed * 3.0) * cos(vUv.y * 36.0 + uTime * 4.8);
        float motes = smoothstep(0.76, 0.99, d1 * 0.55 + d2 * 0.45) * radial * smoothstep(0.12, 0.82, vUv.y);
        float density = (radial * vertical * 0.14 + halo * 0.22 + motes * 0.16) * vCol.w;
        if (density < 0.002) discard;
        vec3 col = mix(vCol.rgb, vec3(1.0, 0.96, 0.90), halo * 0.40 + motes * 0.35);
        gl_FragColor = vec4(col * density, density);
        #include <colorspace_fragment>
      }
    `,
  });

  const mesh = new THREE.InstancedMesh(geo, mat, n);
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
