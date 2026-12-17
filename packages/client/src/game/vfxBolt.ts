// The long axis follows the homing shot in world space. The facets span its projected normal,
// so a shot crossing the lane and one travelling up it have the same readable cutting edge.
import * as THREE from "three";

export function boltGeometry(): THREE.BufferGeometry {
  const geometry = new THREE.PlaneGeometry(1, 1);
  geometry.boundingSphere = new THREE.Sphere(new THREE.Vector3(), 1.8);
  return geometry;
}

export function boltMaterial(color: number): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({
    uniforms: { ink: { value: new THREE.Color(color) }, opacity: { value: 1 }, burning: { value: 0 } },
    transparent: true, depthWrite: false, side: THREE.DoubleSide,
    vertexShader: /* glsl */ `
      varying vec2 v;
      void main() {
        v = uv;
        vec3 axis = modelViewMatrix[2].xyz;
        vec2 normal = normalize(vec2(-axis.y, axis.x) + vec2(0.00001, 0.0));
        vec4 eye = modelViewMatrix[3];
        eye.xyz += axis * (uv.x - 1.0) * 1.60;
        eye.xy += normal * position.y * 0.33 * length(modelViewMatrix[1].xyz);
        gl_Position = projectionMatrix * eye;
      }`,
    fragmentShader: /* glsl */ `
      uniform vec3 ink;
      uniform float opacity;
      uniform float burning;
      varying vec2 v;
      void main() {
        float x = v.x;
        float y = v.y * 2.0 - 1.0;
        float tail = smoothstep(0.0, 0.82, x);
        float width = 0.10 + tail * 0.78;
        float tip = max(0.0, (x - 0.82) / 0.18);
        float distanceToAxis = y*y/(width*width) + tip*tip;
        float alpha = (1.0 - smoothstep(0.45, 1.0, distanceToAxis)) * smoothstep(0.0, 0.42, x);
        if (alpha < 0.01) discard;
        vec3 hot = mix(ink, vec3(1.0), tail * exp(-4.0*distanceToAxis));
        vec3 face = mix(hot, vec3(1.0,0.28,0.05), burning*(1.0-tail)*0.7);
        gl_FragColor = vec4(face, alpha * opacity);
        #include <colorspace_fragment>
      }`,
  });
}
