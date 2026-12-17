// Shared dynamic combat point lights cast by abilities onto wet asphalt puddles, nearby Operative figures,
// and lane units. Pre-allocated pool (MAX_FX_LIGHTS = 6) with zero per-frame allocations; feeds uniforms
// directly into rainFilm.ts (wet street), figureShader.ts (Operatives), and unitShader.ts (Drones/Neutrals).
import * as THREE from "three";

export const MAX_FX_LIGHTS = 6;

export interface FxLightSlot {
  active: boolean;
  /** World X, height Y, world Z, radius (metres). */
  x: number;
  y: number;
  z: number;
  radius: number;
  /** Linear RGB colour. */
  r: number;
  g: number;
  b: number;
  /** Peak intensity in scene-referred linear light units. */
  peak: number;
  born: number;
  attack: number;
  life: number;
  /** Optional tag for continuous lights updated every frame (e.g. Uplink, Dash, Q projectile). */
  tag: number;
  priority: number;
}

const posArr: THREE.Vector4[] = Array.from({ length: MAX_FX_LIGHTS }, () => new THREE.Vector4(0, 1, 0, 1));
const colArr: THREE.Vector4[] = Array.from({ length: MAX_FX_LIGHTS }, () => new THREE.Vector4(0, 0, 0, 0));

/** Shared uniform block consumed by kitShader (wet ground), figureShader (Operatives), and unitShader (Drones). */
export const fxLightUniforms = {
  fxLightPos: { value: posArr },
  fxLightCol: { value: colArr },
  fxLightCount: { value: 0 },
};

/**
 * GLSL fragment snippet for rain-soaked street paving (`rainFilm.ts`): computes rich electric-neon wet-asphalt
 * puddle reflections, anisotropic vertical specular reflection columns, and high-frequency rain-ripple glints
 * from up to 6 active ability lights — never flat pastel cutouts.
 */
export const FX_LIGHT_GROUND_GLSL = /* glsl */ `
  uniform vec4 fxLightPos[${MAX_FX_LIGHTS}];
  uniform vec4 fxLightCol[${MAX_FX_LIGHTS}];
  uniform int fxLightCount;

  vec3 fxNeonLight(vec3 c) {
    float mx = max(c.r, max(c.g, c.b));
    float mn = min(c.r, min(c.g, c.b));
    vec3 pure = max(c - vec3(mn * 0.92), vec3(0.0));
    float pmx = max(pure.r, max(pure.g, pure.b));
    vec3 res = pmx > 1e-4 ? pure * (mx / pmx) : c;
    if (res.r > res.g * 2.0 && res.b > res.g * 1.5) {
      res.b = min(1.0, res.b * 1.36);
    }
    return res;
  }

  // A wet road mirrors a light as a streak that runs toward the camera and breaks up on the ripples. The streak
  // is what ties an effect to the ground; a wide pool of colour would read as paint on the road.
  vec3 fxGroundSpill(vec2 xz, vec2 bend, float puddle, float facet) {
    if (fxLightCount <= 0) return vec3(0.0);
    vec2 q = xz + bend * vec2(0.38, 0.68);
    float grain = texture2D(rainGrain, q * vec2(0.21, 1.35)).g;
    float columns = pow(0.5 + 0.5 * sin(q.x * 7.3 + sin(q.x * 2.1) * 2.4 + grain * 2.0), 2.2);
    float ripples = 0.42 + 0.58 * smoothstep(0.25, 0.75, 0.5 + 0.5 * sin(q.y * 31.0 + sin(q.x * 3.7) * 1.8 + grain * 5.0));
    float wet = mix(0.30, 1.0, pow(clamp(puddle, 0.0, 1.0), 1.3)) * (0.70 + 0.30 * clamp(facet, 0.0, 1.0));

    vec3 acc = vec3(0.0);
    for (int i = 0; i < ${MAX_FX_LIGHTS}; i++) {
      if (i >= fxLightCount) break;
      vec4 lp = fxLightPos[i];
      vec4 lc = fxLightCol[i];
      if (lc.w < 0.005) continue;
      // However large a light's reach on figures is, its mirror image on the road stays a narrow streak.
      float rad = clamp(lp.w, 0.6, 2.6);
      vec2 d = q - lp.xz;
      if (abs(d.x) > rad || abs(d.y) > rad * 2.2) continue;
      float across = d.x / (rad * 0.30);
      float reach = d.y > 0.0 ? rad * 1.25 : rad * 0.30;
      float down = d.y / reach;
      float streak = exp(-across * across) * exp(-down * down * 1.7) * (0.25 + 0.75 * columns) * ripples;
      float foot = exp(-dot(d, d) / (rad * rad * 0.05)) * 0.7;
      acc += fxNeonLight(lc.rgb) * (streak + foot) * wet * lc.w;
    }
    float pk = max(acc.r, max(acc.g, acc.b));
    return pk > 0.001 ? acc * (2.5 / (1.0 + pk * 0.6)) : vec3(0.0);
  }
`;

/**
 * GLSL fragment snippet for Operative figures (`figureShader.ts`) and units (`unitShader.ts`):
 * adds real directional diffuse bounce and crisp anime grazing rim highlights from nearby ability lights.
 */
export const FX_LIGHT_SURFACE_GLSL = /* glsl */ `
  uniform vec4 fxLightPos[${MAX_FX_LIGHTS}];
  uniform vec4 fxLightCol[${MAX_FX_LIGHTS}];
  uniform int fxLightCount;
  vec3 fxSurfaceLight(vec3 worldPos, vec3 N, vec3 V, vec3 baseCol) {
    if (fxLightCount <= 0) return vec3(0.0);
    vec3 acc = vec3(0.0);
    float ndv = clamp(dot(N, V), 0.0, 1.0);
    float rimBase = pow(max(1.0 - ndv, 1e-4), 1.95);
    for (int i = 0; i < ${MAX_FX_LIGHTS}; i++) {
      if (i >= fxLightCount) break;
      vec4 lp = fxLightPos[i];
      vec4 lc = fxLightCol[i];
      if (lc.w < 0.005) continue;
      vec3 toL = lp.xyz - worldPos;
      float distSq = dot(toL, toL);
      float rad = max(lp.w, 0.5);
      float atten = 1.0 / (1.0 + distSq / (rad * rad * 0.9));
      float cut = 1.0 - smoothstep(rad * rad * 1.5, rad * rad * 3.8, distSq);
      float falloff = atten * cut * lc.w;
      if (falloff < 0.004) continue;
      vec3 L = toL * inversesqrt(max(distSq, 1e-5));
      float ndl = max(dot(N, L), 0.0);
      float cel = smoothstep(0.04, 0.50, ndl);
      float rim = smoothstep(0.16, 0.70, rimBase) * smoothstep(-0.28, 0.55, dot(N, L));
      acc += lc.rgb * falloff * (baseCol * cel * 1.1 + rim * 2.0 + vec3(0.22) * cel);
    }
    return min(acc, vec3(2.0));
  }
`;

export class FxLightPool {
  private readonly slots: FxLightSlot[];
  private readonly tmpColor = new THREE.Color();

  constructor() {
    this.slots = Array.from({ length: MAX_FX_LIGHTS * 2 }, () => ({
      active: false,
      x: 0,
      y: 1,
      z: 0,
      radius: 3,
      r: 1,
      g: 1,
      b: 1,
      peak: 1,
      born: 0,
      attack: 0.03,
      life: 0.35,
      tag: 0,
      priority: 1,
    }));
  }

  /** Spawns a transient flash/glow light (e.g. hit burst, nova peak, dash launch, slam crater). */
  burst(
    now: number,
    x: number,
    y: number,
    z: number,
    hex: number,
    radius: number,
    peak: number,
    life: number,
    attack = 0.025,
    priority = 1,
  ): void {
    const slot = this.allocSlot(priority);
    this.tmpColor.setHex(hex);
    slot.active = true;
    slot.x = x;
    slot.y = y;
    slot.z = z;
    slot.radius = radius;
    slot.r = this.tmpColor.r;
    slot.g = this.tmpColor.g;
    slot.b = this.tmpColor.b;
    slot.peak = peak;
    slot.born = now;
    slot.attack = Math.max(0.008, attack);
    slot.life = Math.max(0.04, life);
    slot.tag = 0;
    slot.priority = priority;
  }

  /** Updates or creates a continuous tracked light (e.g. Uplink channel, Q lance in flight, active Dash). */
  hold(
    now: number,
    tag: number,
    x: number,
    y: number,
    z: number,
    hex: number,
    radius: number,
    intensity: number,
    ttl = 0.08,
    priority = 2,
  ): void {
    let slot = this.slots.find((s) => s.active && s.tag === tag);
    if (!slot) slot = this.allocSlot(priority);
    this.tmpColor.setHex(hex);
    slot.active = true;
    slot.x = x;
    slot.y = y;
    slot.z = z;
    slot.radius = radius;
    slot.r = this.tmpColor.r;
    slot.g = this.tmpColor.g;
    slot.b = this.tmpColor.b;
    slot.peak = intensity;
    slot.born = now;
    slot.attack = 0.001;
    slot.life = ttl;
    slot.tag = tag;
    slot.priority = priority;
  }

  private allocSlot(priority: number): FxLightSlot {
    for (const s of this.slots) if (!s.active) return s;
    let best = this.slots[0];
    for (const s of this.slots) {
      const sScore = (s.priority < priority ? -10 : 0) + s.priority;
      const bScore = (best.priority < priority ? -10 : 0) + best.priority;
      if (sScore < bScore || (sScore === bScore && s.born < best.born)) best = s;
    }
    return best;
  }

  /** Updates envelopes and uploads the top `MAX_FX_LIGHTS` lights to the shared shader uniform block. */
  update(now: number, budgetScale = 1): void {
    let activeCount = 0;
    const candidates: { s: FxLightSlot; strength: number }[] = [];
    for (const s of this.slots) {
      if (!s.active) continue;
      const age = now - s.born;
      if (age >= s.life || age < -0.05) {
        s.active = false;
        continue;
      }
      const a = Math.max(0, age);
      const env =
        s.tag !== 0
          ? 1 - Math.max(0, a / Math.max(0.01, s.life))
          : a < s.attack
            ? a / s.attack
            : Math.pow(Math.max(0, 1 - (a - s.attack) / Math.max(0.01, s.life - s.attack)), 1.45);
      const strength = s.peak * env * budgetScale;
      if (strength > 0.006) candidates.push({ s, strength });
    }
    candidates.sort((a, b) => b.s.priority * 4 + b.strength - (a.s.priority * 4 + a.strength));
    const n = Math.min(MAX_FX_LIGHTS, candidates.length);
    for (let i = 0; i < n; i++) {
      const { s, strength } = candidates[i];
      posArr[i].set(s.x, s.y, s.z, s.radius);
      colArr[i].set(s.r, s.g, s.b, strength);
      activeCount++;
    }
    for (let i = activeCount; i < MAX_FX_LIGHTS; i++) {
      colArr[i].set(0, 0, 0, 0);
    }
    fxLightUniforms.fxLightCount.value = activeCount;
  }

  clear(): void {
    for (const s of this.slots) s.active = false;
    for (let i = 0; i < MAX_FX_LIGHTS; i++) colArr[i].set(0, 0, 0, 0);
    fxLightUniforms.fxLightCount.value = 0;
  }
}
