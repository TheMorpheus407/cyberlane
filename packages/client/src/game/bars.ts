// Health bars in the world: one instanced draw, every bar a quad turned to the camera and sized in metres, so the
// bars grow and shrink with the zoom like the units they belong to. The fragment shader draws the bar as a flat
// vector element: an ink frame, a dark track in the team's shade, the fill in the team colour with one lighter
// band (the cel look's two tones), a white chunk for the Integrity just lost that drains after the hit, separators
// every 100 Integrity on Operatives, and the last-hit mark. Drawn over everything (a figure never hides a bar).
import * as THREE from "three";
import { compileWithTarget, type PrecompileRenderer } from "./render/shaderPrecompile.ts";

export const BAR_CAPACITY = 320;

export interface BarOptions {
  /** A stable id (entity or structure): the bar remembers its last fill and shows the loss as a draining chunk. */
  key?: number;
  /** Separators: how many equal parts the bar has (Operatives: one per 100 Integrity). */
  segments?: number;
  /** The own Operative: a cool-white frame. */
  own?: boolean;
}

const VERT = /* glsl */ `
  attribute vec4 aData;  // frac, lag, mark, segments
  attribute vec4 aColor; // rgb, dim
  attribute vec2 aSize;  // width, height in metres (inner)
  attribute float aOwn;
  attribute vec2 aOffset;
  uniform float viewportWidth;
  uniform float structureMargin;
  varying vec2 vP;       // metres from the bar's centre
  varying vec4 vData;
  varying vec4 vColor;
  varying vec2 vSize;
  varying float vOwn;
  void main() {
    vData = aData;
    vColor = aColor;
    vSize = aSize;
    vOwn = max(aOwn, 0.0);
    vec2 outer = aSize + vec2(${(2 * 0.045).toFixed(3)});
    vP = position.xy * outer;
    vec4 c = instanceMatrix * vec4(0.0, 0.0, 0.0, 1.0);
    vec4 mv = viewMatrix * modelMatrix * c;
    mv.xy += vP;
    gl_Position = projectionMatrix * mv;
    gl_Position.xy += aOffset * gl_Position.w;
    if (aOwn < -0.5) {
      float ndcScale = projectionMatrix[0][0] / gl_Position.w;
      float margin = 2.0 * structureMargin / viewportWidth;
      float halfBar = min(outer.x * ndcScale * 0.5, 1.0 - margin);
      float centre = gl_Position.x / gl_Position.w - vP.x * ndcScale;
      float edge = 1.0 - margin - halfBar;
      gl_Position.x = (clamp(centre, -edge, edge) + position.x * 2.0 * halfBar) * gl_Position.w;
    }
  }
`;

const FRAG = /* glsl */ `
  varying vec2 vP;
  varying vec4 vData;
  varying vec4 vColor;
  varying vec2 vSize;
  varying float vOwn;
  void main() {
    vec2 hs = vSize * 0.5;
    vec2 d = abs(vP) - hs;
    float px = max(fwidth(vP.x), 1e-5);
    float inside = 1.0 - smoothstep(-px, px, max(d.x, d.y));
    vec3 frame = mix(vec3(0.035, 0.043, 0.075), vec3(0.86, 0.93, 1.0), vOwn);
    float u = (vP.x + hs.x) / vSize.x;
    float v = (vP.y + hs.y) / vSize.y;
    vec3 team = vColor.rgb * vColor.a;
    vec3 track = team * 0.16 + vec3(0.03, 0.035, 0.06);
    vec3 fill = mix(team, vec3(1.0), 0.28 * step(0.56, v) * vColor.a);
    if (vOwn > 0.5) fill = mix(vec3(0.09,0.84,0.74), team, step(v, 0.21));
    float pu = max(fwidth(u), 1e-5);
    float f = 1.0 - smoothstep(vData.x - pu, vData.x + pu, u);
    float l = 1.0 - smoothstep(vData.y - pu, vData.y + pu, u);
    vec3 col = mix(track, vec3(1.0, 0.97, 0.92), l);
    col = mix(col, fill, f);
    if (vData.w > 1.5) {
      float s = u * vData.w;
      float line = 1.0 - smoothstep(0.6, 1.6, abs(s - floor(s + 0.5)) / max(fwidth(s), 1e-5));
      float interior = step(0.5, s) * step(s, vData.w - 0.5);
      col = mix(col, vec3(0.035, 0.043, 0.075), 0.8 * line * interior * f * step(v, 0.62));
    }
    if (vData.z > 0.0 && vData.z < 1.0) {
      float m = 1.0 - smoothstep(1.0, 2.0, abs(u - vData.z) / pu);
      col = mix(col, vec3(1.0), m);
    }
    if (vOwn > 0.5) {
      float chevron = abs(u - 0.068) * 11.0 + abs(v - 0.5);
      col = mix(col, vec3(0.06,0.08,0.13), 1.0-smoothstep(0.55,0.65,chevron));
      col = mix(col, vec3(0.92,0.98,1.0), 1.0-smoothstep(0.32,0.44,chevron));
    }
    col = mix(frame, col, inside);
    gl_FragColor = vec4(col, mix(0.92, 1.0, inside) * min(1.0,vColor.a * 1.8));
    #include <colorspace_fragment>
  }
`;

export class BarLayer {
  private readonly viewportWidth = { value: 1600 };
  private readonly structureMargin = { value: 12 };
  private readonly mesh: THREE.InstancedMesh;
  private readonly data: THREE.InstancedBufferAttribute;
  private readonly color: THREE.InstancedBufferAttribute;
  private readonly size: THREE.InstancedBufferAttribute;
  private readonly own: THREE.InstancedBufferAttribute;
  private readonly offset = new THREE.InstancedBufferAttribute(new Float32Array(BAR_CAPACITY * 2), 2);
  layout?: (id: number, x: number, h: number, y: number, width: number, operative: boolean) => { x: number; y: number } | null;
  private readonly keys = new Float64Array(BAR_CAPACITY);
  private n = 0;
  private seconds = 0;
  private readonly m = new THREE.Matrix4();
  private readonly c = new THREE.Color();
  private readonly lag = new Map<number, { lag: number; hold: number; seen: boolean }>();

  private readonly overlay = new THREE.Scene();

  constructor() {
    const geo = new THREE.PlaneGeometry(1, 1);
    this.data = new THREE.InstancedBufferAttribute(new Float32Array(BAR_CAPACITY * 4), 4);
    this.color = new THREE.InstancedBufferAttribute(new Float32Array(BAR_CAPACITY * 4), 4);
    this.size = new THREE.InstancedBufferAttribute(new Float32Array(BAR_CAPACITY * 2), 2);
    this.own = new THREE.InstancedBufferAttribute(new Float32Array(BAR_CAPACITY), 1);
    for (const a of [this.data, this.color, this.size, this.own]) a.setUsage(THREE.DynamicDrawUsage);
    geo.setAttribute("aData", this.data);
    geo.setAttribute("aColor", this.color);
    geo.setAttribute("aSize", this.size);
    geo.setAttribute("aOwn", this.own);
    geo.setAttribute("aOffset", this.offset.setUsage(THREE.DynamicDrawUsage));
    const mat = new THREE.ShaderMaterial({
      uniforms: { viewportWidth: this.viewportWidth, structureMargin: this.structureMargin },
      vertexShader: VERT, fragmentShader: FRAG, transparent: true, depthTest: false, depthWrite: false,
    });
    this.mesh = new THREE.InstancedMesh(geo, mat, BAR_CAPACITY);
    this.mesh.instanceMatrix.setUsage(THREE.DynamicDrawUsage);
    this.mesh.frustumCulled = false;
    this.mesh.count = 0;
    this.mesh.visible = false;
    this.mesh.matrixAutoUpdate = false;
    this.mesh.matrixWorldAutoUpdate = false;
    this.mesh.updateMatrix();
    this.mesh.renderOrder = 100;
    this.overlay.add(this.mesh);
  }

  private static readonly EMPTY_OPTS: BarOptions = {};
  private static readonly ZERO_OFFSET = { x: 0, y: 0 };

  begin(_camera: THREE.Camera, seconds = 0): void {
    this.n = 0;
    this.seconds = seconds;
    for (const l of this.lag.values()) l.seen = false;
  }

  /** A bar centred at (x, h, y) of `width` metres; `frac` of it filled; optional mark at `markFrac`. */
  add(x: number, h: number, y: number, width: number, height: number, frac: number, color: number, markFrac = -1, dim = 1, opts: BarOptions = BarLayer.EMPTY_OPTS): void {
    if (this.n >= BAR_CAPACITY) return;
    const f = Math.max(0, Math.min(1, frac));
    let lag = f;
    if (opts.key !== undefined) {
      let l = this.lag.get(opts.key);
      if (!l) {
        l = { lag: f, hold: 0, seen: true };
        this.lag.set(opts.key, l);
      }
      l.seen = true;
      if (f > l.lag) l.lag = f;
      else if (f < l.lag - 1e-4) {
        // The lost part stays white for a moment, then drains towards the fill.
        l.hold += this.seconds;
        if (l.hold > 0.22) l.lag = Math.max(f, l.lag - this.seconds * 0.9);
      }
      if (l.lag <= f + 1e-4) l.hold = 0;
      lag = l.lag;
    }
    const offset = opts.key === undefined || !this.layout ? BarLayer.ZERO_OFFSET : this.layout(opts.key, x, h, y, width, !!opts.segments);
    if (offset === null) return;
    const i = this.n++;
    this.keys[i] = opts.key ?? -1;
    this.m.makeTranslation(x, h, y);
    this.mesh.setMatrixAt(i, this.m);
    this.data.setXYZW(i, f, lag, markFrac, opts.segments ?? 0);
    this.c.setHex(color);
    this.color.setXYZW(i, this.c.r, this.c.g, this.c.b, dim);
    this.size.setXY(i, width, height);
    this.own.setX(i, opts.own ? 1 : (opts.key ?? 0) >= 1e6 ? -1 : 0);
    this.offset.setXY(i, offset.x, offset.y);
  }

  end(plates?: ReadonlyMap<number, { x: number; y: number }>, width = 1, height = 1, structureMargin = 12): void {
    this.viewportWidth.value = Math.max(8, width);
    this.structureMargin.value = Math.max(2, structureMargin);
    if (plates) for (let i = 0; i < this.n; i++) {
      const plate = plates.get(this.keys[i]);
      if (plate) this.offset.setXY(i, 2 * plate.x / width, -2 * plate.y / height);
    }
    for (const [k, l] of this.lag) if (!l.seen) this.lag.delete(k);
    this.mesh.count = this.n;
    this.mesh.visible = this.n > 0;
    if (this.n > 0) {
      this.mesh.instanceMatrix.clearUpdateRanges();
      this.mesh.instanceMatrix.addUpdateRange(0, this.n * 16);
      this.mesh.instanceMatrix.needsUpdate = true;
      for (const a of [this.data, this.color, this.size, this.own, this.offset]) {
        a.clearUpdateRanges();
        a.addUpdateRange(0, this.n * a.itemSize);
        a.needsUpdate = true;
      }
    }
  }

  precompile(renderer: PrecompileRenderer, camera: THREE.Camera): void {
    compileWithTarget(renderer, this.overlay, camera, null);
  }

  render(renderer: THREE.WebGLRenderer, camera: THREE.Camera): void {
    if (this.n === 0) return;
    const clear = renderer.autoClear;
    renderer.autoClear = false;
    renderer.render(this.overlay, camera);
    renderer.autoClear = clear;
  }

  dispose(): void {
    this.mesh.geometry.dispose();
    (this.mesh.material as THREE.Material).dispose();
  }
}
