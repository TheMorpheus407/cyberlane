import * as THREE from "three";
import type { AccessCover } from "./accessPlan.ts";
import { worldImage } from "./assetUrl.ts";
import { FOG_GLSL, worldUniforms } from "./shaderCommon.ts";
import { streamTexture } from "./streamTexture.ts";

export function accessCovers(covers: AccessCover[], reflection: THREE.Texture): { group: THREE.Group; dispose(): void } {
  const group = new THREE.Group();
  const geometry = new THREE.PlaneGeometry(1, 1).rotateX(-Math.PI / 2);
  const pose = new THREE.Object3D();
  const textures: THREE.Texture[] = [];
  const materials: THREE.ShaderMaterial[] = [];
  for (const kind of ["grate", "manhole"] as const) {
    const entries = covers.filter(c => c.kind === kind);
    if (!entries.length) continue;
    const steel = streamTexture(worldImage(kind), "#283242");
    const mat = new THREE.ShaderMaterial({
      defines: kind === "manhole" ? { ROUND: 1, GROUND_FOG: 1 } : { GROUND_FOG: 1 },
      uniforms: {
        steel: { value: steel }, reflection: { value: reflection },
        fogMap: worldUniforms.fogMap, mapSize: worldUniforms.mapSize
      },
      vertexShader: `
        varying vec2 panel;
        varying vec3 world;
        varying vec3 eyeLocal;
        varying vec2 extent;
        void main() {
          panel = uv;
          world = (instanceMatrix * vec4(position,1.0)).xyz;
          extent = vec2(length(instanceMatrix[0].xyz), length(instanceMatrix[2].xyz));
          vec3 toEye = cameraPosition - world;
          eyeLocal = vec3(dot(toEye, instanceMatrix[0].xyz) / extent.x, toEye.y, dot(toEye, instanceMatrix[2].xyz) / extent.y);
          gl_Position = projectionMatrix * viewMatrix * vec4(world,1.0);
        }`,
      fragmentShader: `
        varying vec2 panel;
        varying vec3 world;
        varying vec3 eyeLocal;
        varying vec2 extent;
        uniform sampler2D steel;
        uniform sampler2D reflection;
        ${FOG_GLSL}
        void main() {
          #ifdef ROUND
            if (length(panel - 0.5) > 0.493) discard;
          #endif
          vec3 c = texture2D(steel,panel).rgb;
          vec3 light = texture2D(reflection,world.xz / mapSize).rgb;
          float ridge = smoothstep(0.012,0.15,c.b);
          vec3 cover = c * vec3(0.64,0.75,0.91) + ridge * light * light * 0.39;
          #ifndef ROUND
            // A grate is open: between the bars the eye goes down into the drain. The same painted bars, looked up a
            // hand's width below the surface along the line of sight, are the far wall of each slot; where that
            // deeper look is open too there is only the dark of the drain, with a trace of the street's light.
            vec3 e = normalize(eyeLocal);
            vec2 down = -e.xz / max(e.y, 0.25) * 0.09 / extent;
            float below = smoothstep(0.012,0.15,texture2D(steel,panel + vec2(down.x, -down.y)).b);
            vec3 wall = vec3(0.010,0.014,0.024) + light * 0.035;
            vec3 drain = vec3(0.0015,0.002,0.004) + light * light * 0.012;
            cover = mix(mix(drain, wall, below), cover, ridge);
          #endif
          gl_FragColor = vec4(applyFog(cover,world.xz),1.0);
          #include <colorspace_fragment>
        }`,
    });
    materials.push(mat);
    textures.push(steel);
    const mesh = new THREE.InstancedMesh(geometry, mat, entries.length);
    entries.forEach((c, i) => {
      pose.position.set(c.x, 0.012, c.y);
      pose.rotation.y = -c.angle;
      pose.scale.set(c.width, 1, c.depth);
      pose.updateMatrix();
      mesh.setMatrixAt(i, pose.matrix);
    });
    group.add(mesh);
  }
  return {
    group, dispose() {
      for (const obj of group.children) if (obj instanceof THREE.InstancedMesh) obj.dispose();
      for (const texture of textures) texture.dispose();
      for (const material of materials) material.dispose();
      geometry.dispose();
    }
  };
}
