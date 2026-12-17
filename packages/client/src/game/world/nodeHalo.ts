// Subtle pavement-integrated hexagonal perimeter markings around Defense Nodes and Gates
// (thin dark-grooved inset border + low-emissive team accents, strictly dimmer than Operative rings).
import * as THREE from "three";
import type { MapData } from "@cyberlane/protocol";
import { TEAM_COLOR } from "../colors.ts";
import { FOG_GLSL, worldUniforms } from "./shaderCommon.ts";

export function nodeHexRings(map: MapData) {
  const nodes = map.structures.filter(s => s.kind !== "core");
  const geo = new THREE.PlaneGeometry(1, 1).rotateX(-Math.PI / 2);
  const colors = new Float32Array(nodes.length * 3);
  const radii = new Float32Array(nodes.length);
  const c = new THREE.Color();
  nodes.forEach((s, i) => {
    c.setHex(TEAM_COLOR[s.team]);
    colors[i * 3] = c.r;
    colors[i * 3 + 1] = c.g;
    colors[i * 3 + 2] = c.b;
    // Compact footprint keeps the outer hex cleanly above HOLDFAST DEFENSE NODE lettering.
    radii[i] = s.kind === "gate" ? 2.95 : 2.55;
  });
  geo.setAttribute("iColor", new THREE.InstancedBufferAttribute(colors, 3));
  geo.setAttribute("iRadius", new THREE.InstancedBufferAttribute(radii, 1));

  const mat = new THREE.ShaderMaterial({
    defines: { GROUND_FOG: 1 },
    transparent: true,
    depthWrite: false,
    uniforms: {
      fogMap: worldUniforms.fogMap,
      mapSize: worldUniforms.mapSize,
      walkMap: worldUniforms.walkMap,
    },
    vertexShader: /* glsl */ `
      attribute vec3 iColor;
      attribute float iRadius;
      varying vec2 vLocal;
      varying vec3 vColor;
      varying vec3 vW;
      void main() {
        vLocal = position.xz * 2.0; // -1..1 in quad space
        vColor = iColor;
        vec4 w = instanceMatrix * vec4(position, 1.0);
        vW = w.xyz;
        gl_Position = projectionMatrix * viewMatrix * w;
      }
    `,
    fragmentShader: /* glsl */ `
      uniform sampler2D walkMap;
      varying vec2 vLocal;
      varying vec3 vColor;
      varying vec3 vW;
      ${FOG_GLSL}

      // Exact regular flat-top hexagon SDF (r = inradius).
      float sdHex(vec2 p, float r) {
        const vec3 k = vec3(-0.866025404, 0.5, 0.577350269);
        p = abs(p);
        p -= 2.0 * min(dot(k.xy, p), 0.0) * k.xy;
        p -= vec2(clamp(p.x, -k.z * r, k.z * r), r);
        return length(p) * sign(p.y);
      }

      void main() {
        // Clip strictly to walkable pavement so hex lines never climb onto curbs or walls.
        float walkEdge = texture2D(walkMap, vW.xz / mapSize).r - 0.5;
        float walkMask = 1.0 - smoothstep(-0.008, 0.008, walkEdge);
        if (walkMask < 0.01) discard;

        // Pavement-recessed dark asphalt groove + subtle thin low-emissive team edge (no white core, no bloom).
        float dOuter = sdHex(vLocal, 0.84);
        float dPad = sdHex(vLocal, 0.52);
        float px = max(fwidth(dOuter), 0.005);

        // Dark recessed architectural bevel channel under the hex boundary & subtle inner base plinth seam.
        float groove = (1.0 - smoothstep(0.036 - px, 0.036 + px, abs(dOuter))) * 0.52;
        float innerSeam = (1.0 - smoothstep(0.016 - px, 0.016 + px, abs(dPad))) * 0.34;
        float padTint = (1.0 - smoothstep(-0.02, 0.03, dPad)) * 0.14;

        // Thin, subdued team-tinted inlay strip recessed inside the groove (strictly below bloom threshold & hero rings).
        float thinLine = 1.0 - smoothstep(0.010 - px, 0.010 + px, abs(dOuter));
        float softSpill = exp(-abs(dOuter) * 34.0) * 0.08;

        // Subtle mid-edge / corner technical pips (low luminance, never white-hot).
        float ang = atan(vLocal.y, vLocal.x);
        float corner = smoothstep(0.84, 0.97, abs(cos(ang * 3.0)));
        float cornerTick = (1.0 - smoothstep(0.017 - px, 0.017 + px, abs(dOuter))) * corner * 0.30;

        float darkAlpha = clamp((groove + innerSeam + padTint) * walkMask, 0.0, 0.58);
        float litStrength = clamp((thinLine * 0.50 + softSpill + cornerTick) * walkMask, 0.0, 0.52);
        float alpha = clamp(max(darkAlpha, litStrength), 0.0, 0.62);
        if (alpha < 0.008) discard;

        vec3 darkSlate = vec3(0.014, 0.018, 0.030);
        // Keep team colour saturated and calm (linear max <= 0.48 — zero bloom, subordinate to hero rings & minions).
        vec3 mutedTeam = vColor * 0.46;
        vec3 col = mix(darkSlate, mutedTeam, clamp(litStrength / max(alpha, 0.01), 0.0, 1.0));
        gl_FragColor = vec4(applyFog(col, vW.xz), alpha);
        #include <colorspace_fragment>
      }
    `,
  });

  const mesh = new THREE.InstancedMesh(geo, mat, nodes.length);
  const m = new THREE.Matrix4();
  nodes.forEach((s, i) => {
    const span = radii[i] * 2.35;
    m.makeScale(span, 1, span).setPosition(s.x, 0.014, s.y);
    mesh.setMatrixAt(i, m);
  });
  mesh.instanceMatrix.needsUpdate = true;
  mesh.renderOrder = -1;
  return {
    mesh,
    dispose() {
      mesh.dispose();
      geo.dispose();
      mat.dispose();
    },
  };
}
