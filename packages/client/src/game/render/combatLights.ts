// Shared real-time clock and dynamic combat light uniforms (up to 8 live ability/projectile/impact lights).
// Sampled by the wet-road shader (rippled specular & diffuse ground light pools).
import * as THREE from "three";

export const MAX_COMBAT_LIGHTS = 8;

const posArray = Array.from({ length: MAX_COMBAT_LIGHTS }, () => new THREE.Vector4(0, -100, 0, 1));
const colArray = Array.from({ length: MAX_COMBAT_LIGHTS }, () => new THREE.Vector4(0, 0, 0, 0));

export const combatLightUniforms = {
  uTime: { value: 0 },
  combatLightPos: { value: posArray },
  combatLightCol: { value: colArray },
  combatLightCount: { value: 0 },
};

interface LightCandidate {
  x: number;
  y: number;
  z: number;
  radius: number;
  r: number;
  g: number;
  b: number;
  intensity: number;
  priority: number;
}

const candidates: LightCandidate[] = [];
const tmpColor = new THREE.Color();

export function beginCombatLights(seconds: number): void {
  combatLightUniforms.uTime.value = seconds % 3600;
  candidates.length = 0;
}

export function pushCombatLight(
  x: number,
  y: number,
  z: number,
  radius: number,
  colorHex: number,
  intensity: number,
  priority = intensity,
): void {
  if (intensity <= 0.01 || radius <= 0.05) return;
  tmpColor.setHex(colorHex);
  candidates.push({
    x,
    y,
    z,
    radius,
    r: tmpColor.r,
    g: tmpColor.g,
    b: tmpColor.b,
    intensity,
    priority,
  });
}

export function endCombatLights(focusX: number, focusZ: number): void {
  if (candidates.length === 0) {
    combatLightUniforms.combatLightCount.value = 0;
    return;
  }
  // Rank lights near the active camera focus highest so off-screen skirmishes never evict in-frame casts.
  candidates.sort((a, b) => {
    const da = Math.hypot(a.x - focusX, a.z - focusZ);
    const db = Math.hypot(b.x - focusX, b.z - focusZ);
    const sa = a.priority / (1 + da * 0.08);
    const sb = b.priority / (1 + db * 0.08);
    return sb - sa;
  });
  const n = Math.min(MAX_COMBAT_LIGHTS, candidates.length);
  combatLightUniforms.combatLightCount.value = n;
  for (let i = 0; i < n; i++) {
    const c = candidates[i];
    posArray[i].set(c.x, c.y, c.z, c.radius);
    colArray[i].set(c.r, c.g, c.b, c.intensity);
  }
}

export const COMBAT_GROUND_LIGHT_GLSL = /* glsl */ `
  uniform vec4 combatLightPos[${MAX_COMBAT_LIGHTS}];
  uniform vec4 combatLightCol[${MAX_COMBAT_LIGHTS}];
  uniform int combatLightCount;

  // Dynamic rain-rippled specular + diffuse light pools cast onto the wet road by live abilities, projectiles, and impacts.
  vec3 combatGroundLight(vec2 xz, vec2 bend, float puddle, float facet) {
    if (combatLightCount <= 0) return vec3(0.0);
    vec3 sum = vec3(0.0);
    for (int i = 0; i < ${MAX_COMBAT_LIGHTS}; i++) {
      if (i >= combatLightCount) break;
      vec4 lp = combatLightPos[i];
      vec4 lc = combatLightCol[i];
      vec2 d = xz - lp.xz;
      float r = max(lp.w, 0.5);
      float dist2 = dot(d, d);
      float maxR2 = r * r * 2.4;
      if (dist2 > maxR2) continue;
      // Tight localized ground bounce directly beneath the ability/bolt (never washes out the wider lane)
      float diffuse = exp(-dist2 / (r * r * 0.28));
      // Wet-road specular streak elongated subtly toward camera (+Z) and broken crisply by rain ripples
      vec2 rd = (d + bend * mix(0.24, 0.10, puddle)) / vec2(r * 0.36, r * 0.88);
      rd.y -= 0.26;
      float spec = exp(-dot(rd, rd) * 2.8) * mix(0.35, 1.15, puddle) * (0.45 + 0.72 * facet);
      sum += lc.rgb * lc.w * (diffuse * 0.34 + spec * 0.52);
    }
    // Keep peak dynamic ability bounce luminous and richly saturated without creating chalky blobs.
    float pk = max(sum.r, max(sum.g, sum.b));
    return pk > 0.001 ? sum * (min(pk, 0.58) / (1.0 + pk * 0.62)) / pk * 0.92 : vec3(0.0);
  }
`;
