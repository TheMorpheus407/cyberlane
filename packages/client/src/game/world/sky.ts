import { worldImage } from "./assetUrl.ts";
import * as THREE from "three";

import { streamTexture } from "./streamTexture.ts";

const horizon = worldImage("skyline");

export function eveningSky(): THREE.Mesh<THREE.BufferGeometry, THREE.ShaderMaterial> {
  const geometry = new THREE.BufferGeometry();
  geometry.setAttribute("position", new THREE.Float32BufferAttribute([-1, -1, 0, 3, -1, 0, -1, 3, 0], 3));
  const material = new THREE.ShaderMaterial({
    uniforms: { horizon: { value: streamTexture(horizon,"#233850") } },
    vertexShader: `
      varying vec3 ray;
      void main() {
        vec4 eye = inverse(projectionMatrix) * vec4(position.xy, 1.0, 1.0);
        ray = transpose(mat3(viewMatrix)) * eye.xyz;
        gl_Position = vec4(position.xy, 1.0, 1.0);
      }`,
    fragmentShader: `
      varying vec3 ray;
      uniform sampler2D horizon;
      void main() {
        vec3 dir = normalize(ray);
        float height = smoothstep(-0.85, 0.4, dir.y);
        vec3 mist = mix(vec3(0.023, 0.037, 0.065), vec3(0.112, 0.151, 0.214), height);
        mist += vec3(0.065, 0.026, 0.012) * max(0.0, -dir.x) * height;
        vec2 uv = vec2(0.5 + atan(dir.x,-dir.z)/6.28318, clamp(0.6 + dir.y * 0.7,0.02,0.98));
        vec3 skyline = texture2D(horizon,uv).rgb;
        // Lift lit skyscraper windows on the distant horizon so open base railings overlook a luminous city skyline.
        float winGlow = smoothstep(0.32, 0.72, max(skyline.r, max(skyline.g, skyline.b)));
        skyline = skyline * vec3(0.88, 1.02, 1.24) + skyline * winGlow * 0.85;
        gl_FragColor = vec4(mix(skyline,mist,0.14),1.0);
        #include <colorspace_fragment>
      }`,
    depthWrite: false,
  });
  const sky = new THREE.Mesh(geometry, material);
  sky.frustumCulled = false;
  sky.renderOrder = 1000;
  return sky;
}
