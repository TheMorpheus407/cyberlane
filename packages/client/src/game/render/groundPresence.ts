// What stands on the road, as the road shader needs it: a soft contact shadow under every unit and structure and a
// calm patch around it in which the street's lights are quietened, so that figures, rings and bars are the brightest
// things where they stand. Zones and telegraphs calm the road inside their radius.
import * as THREE from "three";
import { MAX_PRESENCE, selectPresence, type Presence } from "./presenceSelect.ts";

const spots = Array.from({ length: MAX_PRESENCE }, () => new THREE.Vector4(0, 0, 0, 0));

export const presenceUniforms = {
  presenceSpot: { value: spots },
  presenceCount: { value: 0 },
};

const pending: Presence[] = [];

export function beginPresence(): void {
  pending.length = 0;
}

export function pushPresence(x: number, z: number, radius: number, weight: number, zone = false): void {
  pending.push({ x, z, radius, weight, zone });
}

export function endPresence(focusX: number, focusZ: number): void {
  const chosen = selectPresence(pending, focusX, focusZ);
  presenceUniforms.presenceCount.value = chosen.length;
  chosen.forEach((p, i) => spots[i].set(p.x, p.z, p.radius, p.zone ? 1 : 0));
}

export const PRESENCE_UNIFORMS_GLSL = /* glsl */ `
  uniform vec4 presenceSpot[${MAX_PRESENCE}];
  uniform int presenceCount;
`;

export const GROUND_PRESENCE_GLSL = /* glsl */ `
  // x: how much the street's lights are quietened here (0..1); y: the shadow right under a body (0..1).
  vec2 groundPresence(vec2 xz) {
    float calm = 0.0;
    float contact = 0.0;
    for (int i = 0; i < ${MAX_PRESENCE}; i++) {
      if (i >= presenceCount) break;
      vec4 s = presenceSpot[i];
      vec2 d = xz - s.xy;
      float dist = length(d);
      if (dist > s.z + 5.0) continue;
      if (s.w > 0.5) {
        calm = max(calm, 1.0 - smoothstep(s.z - 0.05, s.z + 0.3, dist));
        continue;
      }
      // The patch reaches further north (-z), up the screen, where the body, its bar and its name stand.
      float reach = length(d * vec2(1.0, d.y < 0.0 ? 0.52 : 1.0));
      calm = max(calm, 1.0 - smoothstep(s.z + 0.25, s.z + 1.7, reach));
      contact = max(contact, 1.0 - smoothstep(0.25, 1.05, dist / s.z));
    }
    return vec2(calm, contact);
  }
`;
