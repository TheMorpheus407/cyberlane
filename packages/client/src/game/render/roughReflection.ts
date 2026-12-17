// The street's lights as wet asphalt returns them: under every lamp, lit window and sign a short streak that runs
// from the light's mirror image towards the viewer and gives out after a few metres, each strip of asphalt carrying
// it a different distance. Two passes over the planar mirror: the first keeps only what shines and softens it (so
// lettering and mullions do not come through as drawn shapes); the second draws the streaks. A light only reaches a
// spot of ground it can be seen from: the march keeps the horizon of the unlit walls it has crossed (from the
// mirror's depth), so nothing shines through a wall into a yard or a pit.
import * as THREE from "three";
import { compileWithTarget, type PrecompileRenderer } from "./shaderPrecompile.ts";

const SMOOTH_TAPS = 15;
const MARCH_TAPS = 40;
/**
 * How far a light's highlight lies out on the road from the foot of the light, in metres along the ground, at which
 * it has fallen to 1/e: between the two values, varying from one strip of asphalt to the next. By decision the
 * road is calmer than the key image's: the highlights stay at the curb they come from.
 */
export const STREAK_REACH = { short: 0.4, long: 1.1 } as const;
/** The faint tail beyond a highlight: its share of the highlight's strength and how far it carries (metres). */
const STREAK_SHEEN = { share: 0.004, reach: 3.0 } as const;
/** Lights further than this from a spot of ground (metres along the ground) leave nothing on it. */
const LIGHT_RANGE = 12;
/** The march's steps add up to this share of the frame's height; a light this tall on screen counts in full. */
const LIGHT_SPAN = 0.0011;
const VERT = /* glsl */ `
  varying vec2 vUv;
  void main() {
    vUv = position.xy * 0.5 + 0.5;
    gl_Position = vec4(position.xy, 0.0, 1.0);
  }
`;

// The lean of the streaks is a quarter of the true one: at the frame's edges the true direction reads as
// searchlight fans.
const ALONG = /* glsl */ `
  uniform vec2 vertVp;
  vec2 columnAxis(vec2 uv) {
    return vec2((uv.x - vertVp.x) / max(uv.y - vertVp.y, 0.2) * 0.25, 1.0);
  }
`;

const SMOOTH_FRAG = /* glsl */ `
  varying vec2 vUv;
  uniform sampler2D source;
  uniform vec2 texel;
  ${ALONG}
  void main() {
    vec2 along = columnAxis(vUv);
    vec3 sum = vec3(0.0);
    float total = 0.0;
    for (int i = 0; i < ${SMOOTH_TAPS}; i++) {
      float f = float(i) / ${(SMOOTH_TAPS - 1).toFixed(1)};
      // The taps climb the streak and step from side to side (golden-ratio sequence): one pass softens in both
      // directions.
      float side = fract(float(i) * 0.618034) - 0.5;
      vec2 uv = vUv + along * (f * 22.0 * texel.y) + vec2(side * 5.0 * texel.x, 0.0);
      float w = 1.0 - abs(f * 2.0 - 1.0) * 0.85;
      total += w;
      if (uv.y > 0.998 || uv.x < 0.002 || uv.x > 0.998) continue;
      vec4 s = textureLod(source, uv, 1.0);
      float peak = max(s.r, max(s.g, s.b));
      // Only what shines leaves a streak, and the hottest parts (lamps, lettering, the bright of a window) most.
      float hot = smoothstep(0.45, 1.6, peak);
      sum += s.rgb * smoothstep(0.75, 0.9, s.a) * hot * hot * 1.8 * w;
    }
    gl_FragColor = vec4(sum / total, 1.0);
  }
`;

const MARCH_FRAG = /* glsl */ `
  varying vec2 vUv;
  uniform sampler2D lights;
  uniform sampler2D source;
  uniform sampler2D depthMap;
  uniform mat4 unproject;
  uniform vec3 mirrorEye;
  ${ALONG}

  vec3 worldAt(vec2 uv, float depth) {
    vec4 w = unproject * vec4(vec3(uv, depth) * 2.0 - 1.0, 1.0);
    return w.xyz / w.w;
  }
  float stripHash(float n) { return fract(sin(n * 127.1) * 43758.5453); }
  float stripNoise(float x) {
    float i = floor(x), f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(stripHash(i), stripHash(i + 1.0), f);
  }

  void main() {
    vec3 far = worldAt(vUv, 1.0);
    float k = -mirrorEye.y / (far.y - mirrorEye.y);
    if (k <= 0.0 || k >= 1.0) { gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0); return; }
    vec2 ground = mirrorEye.xz + (far.xz - mirrorEye.xz) * k;
    vec2 along = columnAxis(vUv);
    // The ruts of the asphalt run along the lane: each strip carries a light a different distance, so neighbouring
    // streaks end at different lengths and a broad window leaves a ragged hem instead of a curtain.
    float carry = stripNoise(ground.x * 3.1) * 0.5 + stripNoise(ground.x * 9.7 + 7.0) * 0.5;
    float reach = mix(${STREAK_REACH.short.toFixed(3)}, ${STREAK_REACH.long.toFixed(3)}, carry * carry);
    vec3 sum = vec3(0.0);
    float horizon = 0.0;
    float horizonAt = 0.0;
    float t = 0.0;
    float stride = 0.0018;
    for (int i = 0; i < ${MARCH_TAPS}; i++) {
      vec2 uv = vUv + along * t;
      if (uv.y > 0.998 || uv.x < 0.002 || uv.x > 0.998) break;
      float depth = texture2D(depthMap, uv).r;
      float seen = 0.0;
      float fall = 0.0;
      if (depth < 1.0) {
        float kind = textureLod(source, uv, 0.0).a;
        vec3 hit = worldAt(uv, depth);
        float away = distance(hit.xz, ground);
        float slope = hit.y / max(away, 0.05);
        if (kind > 0.08 && kind < 0.5) {
          if (slope > horizon) { horizon = slope; horizonAt = away; }
        } else {
          // Whatever stands in the plane of the wall (its own windows and signs) is not hidden by it.
          seen = max(smoothstep(-0.04, 0.04, slope - horizon), 1.0 - smoothstep(0.5, 0.9, away - horizonAt));
          // Near lights and low ones count most: a sign high on a front leaves little on the road.
          seen *= (1.0 - smoothstep(${(LIGHT_RANGE * 0.55).toFixed(2)}, ${LIGHT_RANGE.toFixed(2)}, away)) / (1.0 + hit.y * hit.y * 0.05);
          fall = exp(-away / reach) + ${STREAK_SHEEN.share.toFixed(3)} * exp(-away / ${STREAK_SHEEN.reach.toFixed(1)});
        }
      }
      sum += texture2D(lights, uv).rgb * seen * fall * stride;
      t += stride;
      stride *= 1.07;
    }
    gl_FragColor = vec4(sum / ${LIGHT_SPAN.toFixed(3)}, 1.0);
  }
`;

export class RoughReflection {
  private readonly lights: THREE.WebGLRenderTarget;
  private readonly columns: THREE.WebGLRenderTarget;
  private readonly scene = new THREE.Scene();
  private readonly camera = new THREE.Camera();
  private readonly geometry = new THREE.BufferGeometry();
  private readonly quad: THREE.Mesh;
  private readonly smooth: THREE.ShaderMaterial;
  private readonly march: THREE.ShaderMaterial;
  private readonly vertVp = { value: new THREE.Vector2(0.5, -0.74) };
  private readonly texel = { value: new THREE.Vector2(1, 1) };
  private readonly vanish = new THREE.Vector4();

  constructor(w: number, h: number, type: THREE.TextureDataType) {
    const options = {
      type,
      colorSpace: THREE.LinearSRGBColorSpace,
      depthBuffer: false,
      stencilBuffer: false,
      minFilter: THREE.LinearFilter,
      magFilter: THREE.LinearFilter,
    };
    this.lights = new THREE.WebGLRenderTarget(w, h, options);
    this.columns = new THREE.WebGLRenderTarget(w, h, options);
    this.texel.value.set(1 / w, 1 / h);
    const base = { depthTest: false, depthWrite: false, vertexShader: VERT };
    this.smooth = new THREE.ShaderMaterial({
      ...base,
      fragmentShader: SMOOTH_FRAG,
      uniforms: { source: { value: null as THREE.Texture | null }, texel: this.texel, vertVp: this.vertVp },
    });
    this.march = new THREE.ShaderMaterial({
      ...base,
      fragmentShader: MARCH_FRAG,
      uniforms: {
        lights: { value: this.lights.texture },
        source: { value: null as THREE.Texture | null },
        depthMap: { value: null as THREE.Texture | null },
        unproject: { value: new THREE.Matrix4() },
        mirrorEye: { value: new THREE.Vector3() },
        vertVp: this.vertVp,
      },
    });
    this.geometry.setAttribute("position", new THREE.Float32BufferAttribute([-1, -1, 0, 3, -1, 0, -1, 3, 0], 3));
    this.quad = new THREE.Mesh(this.geometry, this.smooth);
    this.quad.frustumCulled = false;
    this.scene.add(this.quad);
  }

  get texture(): THREE.Texture {
    return this.columns.texture;
  }

  setSize(w: number, h: number): void {
    this.lights.setSize(w, h);
    this.columns.setSize(w, h);
    this.texel.value.set(1 / w, 1 / h);
  }

  /** Precompiles both streak passes against their linear HDR targets. */
  precompile(renderer: PrecompileRenderer): void {
    const prevMat = this.quad.material;
    try {
      this.quad.material = this.smooth;
      compileWithTarget(renderer, this.scene, this.camera, this.lights);
      this.quad.material = this.march;
      compileWithTarget(renderer, this.scene, this.camera, this.columns);
    } finally {
      this.quad.material = prevMat;
    }
  }

  /** `mirrorViewProj` and `eye` are those of the mirrored camera the `mirror` target was drawn with. */
  draw(renderer: THREE.WebGLRenderer, mirror: THREE.WebGLRenderTarget, mirrorViewProj: THREE.Matrix4, eye: THREE.Vector3): void {
    this.vanish.set(0, 1, 0, 0).applyMatrix4(mirrorViewProj);
    const w = Math.max(1e-4, Math.abs(this.vanish.w)) * Math.sign(this.vanish.w || 1);
    this.vertVp.value.set((this.vanish.x / w) * 0.5 + 0.5, (this.vanish.y / w) * 0.5 + 0.5);
    this.smooth.uniforms.source.value = mirror.texture;
    const u = this.march.uniforms;
    u.source.value = mirror.texture;
    u.depthMap.value = mirror.depthTexture;
    (u.unproject.value as THREE.Matrix4).copy(mirrorViewProj).invert();
    (u.mirrorEye.value as THREE.Vector3).copy(eye);
    this.quad.material = this.smooth;
    renderer.setRenderTarget(this.lights);
    renderer.render(this.scene, this.camera);
    this.quad.material = this.march;
    renderer.setRenderTarget(this.columns);
    renderer.render(this.scene, this.camera);
  }

  dispose(): void {
    this.lights.dispose();
    this.columns.dispose();
    this.geometry.dispose();
    this.smooth.dispose();
    this.march.dispose();
  }
}
