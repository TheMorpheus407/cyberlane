// HDR post-processing pipeline: multi-level Kawase bloom pyramid + hue-preserving filmic night grade.
// Keeps figures, team rings and combat VFX as the brightest, crispest elements while letting emissive
// neon signs, lit shop windows, streetlamps and peak wet-road reflections bloom softly.
import * as THREE from "three";
import type { WorldQuality } from "./quality.ts";
import { compileWithTarget, type PrecompileRenderer } from "./shaderPrecompile.ts";

const FULLSCREEN_VERT = /* glsl */ `
  varying vec2 coord;
  void main() {
    coord = position.xy * 0.5 + 0.5;
    gl_Position = vec4(position.xy, 0.0, 1.0);
  }
`;

// Soft-knee HDR bright-extract with Karis anti-firefly weighting (eliminates sub-pixel flicker during camera pans).
const EXTRACT_FRAG = /* glsl */ `
  varying vec2 coord;
  uniform sampler2D source;
  uniform vec2 texel;
  uniform float threshold;
  uniform float knee;

  vec3 prefilter(vec3 c) {
    c = min(c, vec3(7.0));
    float br = max(c.r, max(c.g, c.b));
    float soft = clamp(br - threshold + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / max(4.0 * knee, 1e-4);
    float contrib = max(soft, br - threshold) / max(br, 1e-4);
    return c * contrib;
  }

  float karisWeight(vec3 c) {
    return 1.0 / (1.0 + dot(c, vec3(0.2126, 0.7152, 0.0722)));
  }

  void main() {
    vec3 s0 = prefilter(texture2D(source, coord).rgb);
    vec3 s1 = prefilter(texture2D(source, coord + vec2(-texel.x, -texel.y)).rgb);
    vec3 s2 = prefilter(texture2D(source, coord + vec2( texel.x, -texel.y)).rgb);
    vec3 s3 = prefilter(texture2D(source, coord + vec2(-texel.x,  texel.y)).rgb);
    vec3 s4 = prefilter(texture2D(source, coord + vec2( texel.x,  texel.y)).rgb);
    float w0 = karisWeight(s0) * 0.40;
    float w1 = karisWeight(s1) * 0.15;
    float w2 = karisWeight(s2) * 0.15;
    float w3 = karisWeight(s3) * 0.15;
    float w4 = karisWeight(s4) * 0.15;
    vec3 col = (s0 * w0 + s1 * w1 + s2 * w2 + s3 * w3 + s4 * w4) / max(w0 + w1 + w2 + w3 + w4, 1e-4);
    gl_FragColor = vec4(col, 1.0);
  }
`;

// 5-tap Dual-Kawase downsample for smooth wide bloom spread.
const DOWN_FRAG = /* glsl */ `
  varying vec2 coord;
  uniform sampler2D source;
  uniform vec2 texel;
  void main() {
    vec3 c = texture2D(source, coord).rgb * 4.0;
    c += texture2D(source, coord + vec2(-texel.x, -texel.y)).rgb;
    c += texture2D(source, coord + vec2( texel.x, -texel.y)).rgb;
    c += texture2D(source, coord + vec2(-texel.x,  texel.y)).rgb;
    c += texture2D(source, coord + vec2( texel.x,  texel.y)).rgb;
    gl_FragColor = vec4(c * 0.125, 1.0);
  }
`;

// 9-tap tent upsample (additive into previous mip level).
const UP_FRAG = /* glsl */ `
  varying vec2 coord;
  uniform sampler2D source;
  uniform vec2 texel;
  uniform float weight;
  void main() {
    vec2 d = texel * 1.15;
    vec3 c = texture2D(source, coord).rgb * 4.0;
    c += (texture2D(source, coord + vec2( d.x, 0.0)).rgb + texture2D(source, coord + vec2(-d.x, 0.0)).rgb
        + texture2D(source, coord + vec2(0.0,  d.y)).rgb + texture2D(source, coord + vec2(0.0, -d.y)).rgb) * 2.0;
    c += texture2D(source, coord + vec2( d.x,  d.y)).rgb + texture2D(source, coord + vec2(-d.x,  d.y)).rgb
       + texture2D(source, coord + vec2( d.x, -d.y)).rgb + texture2D(source, coord + vec2(-d.x, -d.y)).rgb;
    gl_FragColor = vec4(c * (weight / 16.0), 1.0);
  }
`;

// Final linear HDR composite: tight bloom + Amber & Cobalt Blue-Hour colour script + hue-preserving filmic curve + IGN dither.
const COMPOSITE_FRAG = /* glsl */ `
  varying vec2 coord;
  uniform sampler2D frame;
  uniform sampler2D bloomMap;
  uniform float bloomStrength;
  uniform float gradeEnabled;

  // Triangular-PDF Interleaved Gradient Noise dither eliminates 8-bit shadow banding in dark wet asphalt & mist.
  float ignDither(vec2 p) {
    float n1 = fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
    float n2 = fract(52.9829189 * fract(dot(p + vec2(1.0, 2.0), vec2(0.06711056, 0.00583715))));
    return (n1 - n2) * (1.0 / 255.0);
  }

  vec3 nightGrade(vec3 c) {
    // Deep velvety twilight obsidian shadows + crisp midtone/highlight clarity without banding kinks.
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float toe = smoothstep(0.0, 0.22, l);
    c *= mix(0.68, 1.18, toe);
    // Clean deep midnight-sapphire shadow floor.
    c += vec3(0.0002, 0.0008, 0.0028) * (1.0 - toe);

    // Split-tone colour script harmony: cool cobalt depth in low shadows, warm amber clarity in bright highlights,
    // while strictly protecting pure magenta-rose and lime-yellow team hues.
    float hi = smoothstep(0.36, 1.05, l);
    float mx0 = max(c.r, max(c.g, c.b));
    float mn0 = min(c.r, min(c.g, c.b));
    float sat0 = (mx0 - mn0) / max(mx0, 1e-4);
    vec3 shadowSplit = mix(vec3(0.86, 0.94, 1.12), vec3(1.0), toe);
    vec3 warmSplit = mix(vec3(1.0), vec3(1.04, 1.00, 0.95), hi * (1.0 - smoothstep(0.68, 0.95, sat0)));
    c *= shadowSplit * warmSplit;

    // Disciplined jewel-toned vibrance: keeps amber & cobalt neon rich while preserving crisp darks & pure team hues.
    float vib = 0.36 * (1.0 - smoothstep(0.54, 0.94, sat0));
    l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = max(mix(vec3(l), c, 1.0 + vib), vec3(0.0));

    // Hue-preserving filmic highlight shoulder: keeps blazing amber & cobalt neon crisp and saturated instead of bleaching white.
    float peak = max(c.r, max(c.g, c.b));
    if (peak > 0.82) {
      float over = peak - 0.82;
      float compressed = 0.82 + over / (1.0 + over * 1.18);
      vec3 scaled = c * (compressed / peak);
      float hotCore = smoothstep(2.55, 5.6, peak) * 0.14;
      c = mix(scaled, vec3(compressed), hotCore);
    }

    // Subtle vignette framing the arena without darkening top storefronts.
    vec2 p = (coord - vec2(0.5, 0.44)) * vec2(1.16, 1.24);
    float vig = 1.0 - smoothstep(0.56, 1.18, dot(p, p)) * 0.16;
    return clamp(c * vig, 0.0, 1.0);
  }

  void main() {
    vec3 c = texture2D(frame, coord).rgb;
    if (bloomStrength > 0.001) {
      c += texture2D(bloomMap, coord).rgb * bloomStrength;
    }
    if (gradeEnabled > 0.5) {
      c = nightGrade(c);
    } else {
      c = clamp(c, 0.0, 1.0);
    }
    gl_FragColor = vec4(c, 1.0);
    #include <colorspace_fragment>
    gl_FragColor.rgb = clamp(gl_FragColor.rgb + ignDither(gl_FragCoord.xy), 0.0, 1.0);
  }
`;

export interface StreetBloomOptions {
  quality: WorldQuality;
  hdr?: boolean;
  bloom?: boolean;
  grade?: boolean;
}

export class StreetBloom {
  private readonly frame: THREE.WebGLRenderTarget;
  private readonly mips: THREE.WebGLRenderTarget[] = [];
  private readonly geometry = new THREE.BufferGeometry();
  private readonly scene = new THREE.Scene();
  private readonly camera = new THREE.Camera();
  private readonly extractMat: THREE.ShaderMaterial;
  private readonly downMat: THREE.ShaderMaterial;
  private readonly upMat: THREE.ShaderMaterial;
  private readonly compositeMat: THREE.ShaderMaterial;
  private readonly quad: THREE.Mesh;
  private readonly bloomOn: boolean;
  private readonly levels: number;

  constructor(opts: StreetBloomOptions = { quality: "high" }) {
    const useHdr = opts.hdr !== false;
    const type = useHdr ? THREE.HalfFloatType : THREE.UnsignedByteType;
    const colorSpace = useHdr ? THREE.LinearSRGBColorSpace : THREE.SRGBColorSpace;
    const samples = opts.quality === "high" ? 4 : 0;
    this.frame = new THREE.WebGLRenderTarget(1, 1, {
      type,
      colorSpace,
      samples,
      stencilBuffer: true,
      minFilter: THREE.LinearFilter,
      magFilter: THREE.LinearFilter,
    });
    this.bloomOn = opts.bloom !== false && opts.quality !== "low";
    this.levels = !this.bloomOn ? 0 : opts.quality === "high" ? 4 : 2;
    for (let i = 0; i < this.levels; i++) {
      this.mips.push(new THREE.WebGLRenderTarget(1, 1, {
        type,
        colorSpace,
        depthBuffer: false,
        stencilBuffer: false,
        minFilter: THREE.LinearFilter,
        magFilter: THREE.LinearFilter,
      }));
    }

    this.extractMat = new THREE.ShaderMaterial({
      depthTest: false, depthWrite: false, vertexShader: FULLSCREEN_VERT, fragmentShader: EXTRACT_FRAG,
      uniforms: {
        source: { value: this.frame.texture },
        texel: { value: new THREE.Vector2(1 / 1600, 1 / 900) },
        threshold: { value: useHdr ? 1.14 : 0.76 },
        knee: { value: 0.24 },
      },
    });
    this.downMat = new THREE.ShaderMaterial({
      depthTest: false, depthWrite: false, vertexShader: FULLSCREEN_VERT, fragmentShader: DOWN_FRAG,
      uniforms: { source: { value: null }, texel: { value: new THREE.Vector2() } },
    });
    this.upMat = new THREE.ShaderMaterial({
      depthTest: false, depthWrite: false, vertexShader: FULLSCREEN_VERT, fragmentShader: UP_FRAG,
      transparent: true, blending: THREE.AdditiveBlending,
      uniforms: { source: { value: null }, texel: { value: new THREE.Vector2() }, weight: { value: 0.48 } },
    });
    this.compositeMat = new THREE.ShaderMaterial({
      depthTest: false, depthWrite: false, vertexShader: FULLSCREEN_VERT, fragmentShader: COMPOSITE_FRAG,
      uniforms: {
        frame: { value: this.frame.texture },
        bloomMap: { value: this.mips[0]?.texture ?? this.frame.texture },
        bloomStrength: { value: this.bloomOn ? (opts.quality === "high" ? 0.20 : 0.15) : 0 },
        gradeEnabled: { value: opts.grade === false ? 0 : 1 },
      },
    });

    this.geometry.setAttribute("position", new THREE.Float32BufferAttribute([-1, -1, 0, 3, -1, 0, -1, 3, 0], 3));
    this.quad = new THREE.Mesh(this.geometry, this.compositeMat);
    this.quad.frustumCulled = false;
    this.scene.add(this.quad);
  }

  /** Offscreen HDR frame buffer the main scene renders into before bloom and grading. */
  get renderTarget(): THREE.WebGLRenderTarget {
    return this.frame;
  }

  /** Precompiles the bloom pyramid and composite shaders against their exact render targets. */
  precompile(renderer: PrecompileRenderer): void {
    const prevMat = this.quad.material;
    try {
      if (this.levels > 0) {
        this.quad.material = this.extractMat;
        compileWithTarget(renderer, this.scene, this.camera, this.mips[0]);
        if (this.levels > 1) {
          this.quad.material = this.downMat;
          compileWithTarget(renderer, this.scene, this.camera, this.mips[1]);
          this.quad.material = this.upMat;
          compileWithTarget(renderer, this.scene, this.camera, this.mips[0]);
        }
      }
      this.quad.material = this.compositeMat;
      compileWithTarget(renderer, this.scene, this.camera, null);
    } finally {
      this.quad.material = prevMat;
    }
  }

  resize(w: number, h: number): void {
    const rw = Math.max(1, Math.round(w));
    const rh = Math.max(1, Math.round(h));
    this.frame.setSize(rw, rh);
    this.extractMat.uniforms.texel.value.set(1 / rw, 1 / rh);
    let mw = rw;
    let mh = rh;
    for (let i = 0; i < this.mips.length; i++) {
      mw = Math.max(1, mw >> 1);
      mh = Math.max(1, mh >> 1);
      this.mips[i].setSize(mw, mh);
    }
  }

  draw(renderer: THREE.WebGLRenderer, world: THREE.Scene, eye: THREE.Camera): void {
    const previous = renderer.getRenderTarget();
    const prevAutoClear = renderer.autoClear;
    renderer.setRenderTarget(this.frame);
    renderer.render(world, eye);

    if (this.levels > 0) {
      // Bright-extract into mip 0
      this.quad.material = this.extractMat;
      this.extractMat.uniforms.source.value = this.frame.texture;
      renderer.setRenderTarget(this.mips[0]);
      renderer.render(this.scene, this.camera);

      // Progressive downsample down the Kawase pyramid
      this.quad.material = this.downMat;
      for (let i = 1; i < this.levels; i++) {
        const src = this.mips[i - 1];
        this.downMat.uniforms.source.value = src.texture;
        this.downMat.uniforms.texel.value.set(1 / Math.max(1, src.width), 1 / Math.max(1, src.height));
        renderer.setRenderTarget(this.mips[i]);
        renderer.render(this.scene, this.camera);
      }

      // Additive tent upsample back up to mip 0 (tight weights keep halos hugging emissive sources cleanly)
      this.quad.material = this.upMat;
      renderer.autoClear = false;
      for (let i = this.levels - 1; i >= 1; i--) {
        const src = this.mips[i];
        this.upMat.uniforms.source.value = src.texture;
        this.upMat.uniforms.texel.value.set(1 / Math.max(1, src.width), 1 / Math.max(1, src.height));
        this.upMat.uniforms.weight.value = i === 1 ? 0.44 : 0.52;
        renderer.setRenderTarget(this.mips[i - 1]);
        renderer.render(this.scene, this.camera);
      }
      renderer.autoClear = prevAutoClear;
    }

    // Final grade & output to screen
    this.quad.material = this.compositeMat;
    renderer.setRenderTarget(previous);
    renderer.render(this.scene, this.camera);
  }

  dispose(): void {
    this.frame.dispose();
    for (const m of this.mips) m.dispose();
    this.geometry.dispose();
    this.extractMat.dispose();
    this.downMat.dispose();
    this.upMat.dispose();
    this.compositeMat.dispose();
  }
}
