// What a light does to the wet air around it: a small bloom at a lantern's lens, a wide faint glow before a lit shop
// window. One instanced draw of camera-facing cards, depth-tested, so walls and bodies cover them. The light a
// lantern lays on the ground is the world's baked spill (windowReflections.ts), which knows the walls; nothing here
// draws on the ground.
import * as THREE from "three";

export interface LampGlowSpec {
  x: number;
  /** Height of the lens or of the window's middle. */
  y: number;
  z: number;
  r: number;
  g: number;
  b: number;
  /** Radius of the glow in metres. */
  radius: number;
  /** A lit shop window instead of a lamp: wide and faint, without the bright lens. */
  haze?: boolean;
}

export function buildLampGlow(specs: readonly LampGlowSpec[]): { mesh: THREE.Mesh | null; dispose(): void } {
  if (specs.length === 0) return { mesh: null, dispose() {} };
  const quad = new THREE.PlaneGeometry(2, 2);
  const geo = new THREE.InstancedBufferGeometry();
  geo.index = quad.index;
  geo.attributes.position = quad.attributes.position;
  quad.dispose();
  geo.instanceCount = specs.length;
  geo.setAttribute("iAt", new THREE.InstancedBufferAttribute(new Float32Array(specs.flatMap(s => [s.x, s.y, s.z, s.radius])), 4));
  geo.setAttribute("iTint", new THREE.InstancedBufferAttribute(new Float32Array(specs.flatMap(s => [s.r, s.g, s.b, s.haze ? 0 : 1])), 4));
  const mat = new THREE.ShaderMaterial({
    transparent: true,
    depthWrite: false,
    blending: THREE.AdditiveBlending,
    vertexShader: /* glsl */ `
      attribute vec4 iAt;
      attribute vec4 iTint;
      varying vec2 vP;
      varying vec4 vTint;
      void main() {
        vP = position.xy;
        vTint = iTint;
        vec3 right = vec3(viewMatrix[0][0], viewMatrix[1][0], viewMatrix[2][0]);
        vec3 up = vec3(viewMatrix[0][1], viewMatrix[1][1], viewMatrix[2][1]);
        // Drawn a little towards the eye: the lantern's own housing must not cut its glow in half.
        vec3 centre = iAt.xyz + normalize(cameraPosition - iAt.xyz) * 0.3;
        gl_Position = projectionMatrix * viewMatrix * vec4(centre + (right * position.x + up * position.y) * iAt.w, 1.0);
      }
    `,
    fragmentShader: /* glsl */ `
      varying vec2 vP;
      varying vec4 vTint;
      void main() {
        float r = length(vP);
        if (r > 1.0) discard;
        float fade = (1.0 - r) * (1.0 - r);
        float core = exp(-r * r * 46.0) * vTint.a;
        float glow = mix(fade * fade * 0.14, exp(-r * 5.5) * fade * 0.6, vTint.a);
        vec3 col = vTint.rgb * glow + mix(vTint.rgb, vec3(1.0, 0.95, 0.85), 0.5) * core * 1.3;
        gl_FragColor = vec4(col, 1.0);
        #include <colorspace_fragment>
      }
    `,
  });
  const mesh = new THREE.Mesh(geo, mat);
  mesh.frustumCulled = false;
  mesh.renderOrder = 7;
  return {
    mesh,
    dispose() {
      geo.dispose();
      mat.dispose();
    },
  };
}
