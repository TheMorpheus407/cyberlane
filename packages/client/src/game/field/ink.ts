import * as THREE from "three";
import { outlineUniforms } from "../toon.ts";

/** Screen-space ink shared by summons and instanced barrier panels. */
export function fieldInk(): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({
    uniforms: { ...outlineUniforms, widthPx: { value: 1.35 } },
    side: THREE.BackSide,
    polygonOffset: true,
    polygonOffsetFactor: 1,
    polygonOffsetUnits: 1,
    vertexShader: `
      #include <common>
      #include <skinning_pars_vertex>
      uniform vec2 resolution;
      uniform float widthPx;
      void main() {
        #include <beginnormal_vertex>
        #include <skinbase_vertex>
        #include <skinnormal_vertex>
        #include <begin_vertex>
        #include <skinning_vertex>
        mat4 pose=modelViewMatrix;
        #ifdef USE_INSTANCING
          pose*=instanceMatrix;
        #endif
        vec4 clip=projectionMatrix*pose*vec4(transformed,1.0);
        vec2 stroke=(projectionMatrix*vec4(transpose(inverse(mat3(pose)))*objectNormal,0.0)).xy;
        clip.xy+=stroke/max(length(stroke),0.00001)*widthPx*2.0*clip.w/resolution;
        gl_Position=clip;
      }`,
    fragmentShader: `
      uniform vec3 inkColor;
      void main() {
        gl_FragColor=vec4(inkColor,1.);
        #include <colorspace_fragment>
      }`,
  });
}
