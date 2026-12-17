// Single-draw-call GPU-instanced 3D spark, diamond shard, 4-point anime star-flare, and buoyant ember system.
// Zero per-frame allocation (CAPACITY = 512), scene-referred linear HDR radiance for crisp Kawase bloom!
import * as THREE from "three";
import { CLOCK_SLACK } from "./fxKit.ts";

const CAPACITY = 512;

export const SparkKind = {
  /** Velocity-stretched sharp anime spark streak flying along its 3D velocity vector. */
  Streak: 0,
  /** Tumbling 3D faceted geometric diamond shard (pink/apricot/white crystal flakes!). */
  Diamond: 1,
  /** Blinding 4-point anime cross-star flare on impact frames (keyart/ultimate.png & basic_hit.png!). */
  StarFlare: 2,
  /** Buoyant lingering micro-diamond ember drifting lazily upward in the aftermath. */
  Ember: 3,
} as const;
export type SparkKind = (typeof SparkKind)[keyof typeof SparkKind];

interface Spark {
  active: boolean;
  kind: SparkKind;
  x: number;
  y: number;
  z: number;
  vx: number;
  vy: number;
  vz: number;
  gravity: number;
  drag: number;
  size: number;
  stretch: number;
  rot: number;
  vRot: number;
  r: number;
  g: number;
  b: number;
  hdr: number;
  born: number;
  life: number;
}

const SPARK_VERT = /* glsl */ `
  attribute vec3 aPos;
  attribute vec3 aAxisX;
  attribute vec3 aAxisY;
  attribute vec4 aColor;  // rgb (HDR linear), alpha
  attribute vec4 aParams; // kind, age (0..1), unused, unused
  varying vec2 vP;
  varying vec4 vColor;
  varying vec4 vParams;
  void main() {
    vP = position.xy * 2.0;
    vColor = aColor;
    vParams = aParams;
    vec3 w = aPos + aAxisX * vP.x + aAxisY * vP.y;
    gl_Position = projectionMatrix * viewMatrix * vec4(w, 1.0);
  }
`;

const SPARK_FRAG = /* glsl */ `
  varying vec2 vP;
  varying vec4 vColor;
  varying vec4 vParams;

  vec3 boostNeon(vec3 c) {
    float mx = max(c.r, max(c.g, c.b));
    float mn = min(c.r, min(c.g, c.b));
    if (mx - mn < 0.08 * max(mx, 1e-4)) return c; // preserve pure white/warm-white flashes
    vec3 pure = max(c - vec3(mn * 0.84), vec3(0.0));
    float pmx = max(pure.r, max(pure.g, pure.b));
    vec3 res = pmx > 1e-4 ? pure * (mx / pmx) : c;
    if (res.r > res.g * 2.0 && res.b > res.g * 1.5) res.b = min(mx, res.b * 1.32);
    return res;
  }

  void main() {
    vec2 p = vP;
    int kind = int(vParams.x + 0.5);
    float t = clamp(vParams.y, 0.0, 1.0);
    float mask = 0.0;
    float core = 0.0;
    float rimGlow = 0.0;

    if (kind == 0) {
      // Velocity-stretched razor anime spark needle (p.x along velocity, p.y across width)
      float taperedW = mix(0.14, 0.78, smoothstep(-1.0, 0.55, p.x)) * smoothstep(1.0, 0.62, p.x);
      float d = abs(p.y) / max(taperedW, 0.02);
      mask = (1.0 - smoothstep(0.32, 1.0, d)) * smoothstep(-1.0, -0.45, p.x) * smoothstep(1.0, 0.68, p.x);
      core = (1.0 - smoothstep(0.0, 0.36, d)) * smoothstep(-0.15, 0.72, p.x);
    } else if (kind == 1) {
      // Razor-edged faceted geometric anime diamond crystal shard (blazing electric-magenta border + dark-jewel inner facet + crisp highlight!)
      float d = abs(p.x) * 1.62 + abs(p.y) * 0.74;
      float aa = max(fwidth(d) * 1.4, 0.03);
      float body = 1.0 - smoothstep(0.92 - aa, 0.92 + aa, d);
      float halo = exp(-max(0.0, d - 0.74) * 5.8) * 0.55;
      float border = smoothstep(0.46, 0.84, d) * body;
      mask = max(body, halo);
      core = (1.0 - smoothstep(0.08, 0.36, d)) * 0.52;
      rimGlow = border * 1.25;
    } else if (kind == 2) {
      // Crisp 4-point anime star-flare impact burst (razor-thin long cross needles + TIGHT compact hot core — zero giant whiteout!)
      vec2 q = abs(p);
      float spikeH = exp(-q.y * 22.0) * max(0.0, 1.0 - q.x * 0.96);
      float spikeV = exp(-q.x * 22.0) * max(0.0, 1.0 - q.y * 0.96);
      vec2 d45 = abs(vec2(p.x + p.y, p.x - p.y) * 0.7071);
      float diag = (exp(-d45.y * 26.0) * max(0.0, 1.0 - d45.x * 1.55) + exp(-d45.x * 26.0) * max(0.0, 1.0 - d45.y * 1.55)) * 0.50;
      float orb = exp(-dot(p, p) * 34.0);
      mask = clamp(max(max(spikeH, spikeV), max(diag, orb)), 0.0, 1.0);
      core = clamp(orb * 1.1 + max(spikeH, spikeV) * 0.55, 0.0, 1.0);
    } else {
      // Buoyant lingering diamond ember mote with soft neon halo
      float d = abs(p.x) * 1.25 + abs(p.y) * 0.88;
      float halo = exp(-dot(p, p) * 5.5) * 0.55;
      float body = 1.0 - smoothstep(0.45, 0.68, d);
      mask = max(body, halo) * sin(clamp(t, 0.0, 1.0) * 3.14159);
      core = 1.0 - smoothstep(0.12, 0.38, d);
    }

    float fade = kind == 3 ? 1.0 : (1.0 - smoothstep(0.42, 1.0, t));
    float alpha = mask * fade * vColor.a;
    if (alpha < 0.012) discard;

    vec3 baseCol = boostNeon(vColor.rgb);
    float peakC = max(baseCol.r, max(baseCol.g, baseCol.b));
    vec3 col = mix(baseCol, vec3(1.0, 0.96, 0.92) * max(1.35, peakC), core * 0.72);
    col += baseCol * rimGlow * 0.55;
    gl_FragColor = vec4(col, alpha);
    #include <colorspace_fragment>
  }
`;

export class SudoSparkPool {
  private readonly mesh: THREE.InstancedMesh;
  private readonly aPos: THREE.InstancedBufferAttribute;
  private readonly aAxisX: THREE.InstancedBufferAttribute;
  private readonly aAxisY: THREE.InstancedBufferAttribute;
  private readonly aColor: THREE.InstancedBufferAttribute;
  private readonly aParams: THREE.InstancedBufferAttribute;
  private readonly pool: Spark[];
  private cursor = 0;
  private activeCount = 0;
  private readonly tmpC = new THREE.Color();
  private readonly vDir = new THREE.Vector3();
  private readonly vToCam = new THREE.Vector3();
  private readonly vSide = new THREE.Vector3();
  private readonly camRight = new THREE.Vector3();
  private readonly camUp = new THREE.Vector3();

  constructor(scene: THREE.Scene) {
    const geo = new THREE.PlaneGeometry(1, 1);
    const mk = (n: number): THREE.InstancedBufferAttribute => {
      const a = new THREE.InstancedBufferAttribute(new Float32Array(CAPACITY * n), n);
      a.setUsage(THREE.DynamicDrawUsage);
      return a;
    };
    this.aPos = mk(3);
    this.aAxisX = mk(3);
    this.aAxisY = mk(3);
    this.aColor = mk(4);
    this.aParams = mk(4);
    geo.setAttribute("aPos", this.aPos);
    geo.setAttribute("aAxisX", this.aAxisX);
    geo.setAttribute("aAxisY", this.aAxisY);
    geo.setAttribute("aColor", this.aColor);
    geo.setAttribute("aParams", this.aParams);

    const mat = new THREE.ShaderMaterial({
      vertexShader: SPARK_VERT,
      fragmentShader: SPARK_FRAG,
      transparent: true,
      depthWrite: false,
      blending: THREE.AdditiveBlending,
      side: THREE.DoubleSide,
    });
    this.mesh = new THREE.InstancedMesh(geo, mat, CAPACITY);
    this.mesh.frustumCulled = false;
    this.mesh.count = 0;
    this.mesh.visible = false;
    this.mesh.renderOrder = 9.2;
    scene.add(this.mesh);

    this.pool = Array.from({ length: CAPACITY }, () => ({
      active: false,
      kind: SparkKind.Streak,
      x: 0,
      y: 0,
      z: 0,
      vx: 0,
      vy: 0,
      vz: 0,
      gravity: 0,
      drag: 0,
      size: 0.2,
      stretch: 1,
      rot: 0,
      vRot: 0,
      r: 1,
      g: 1,
      b: 1,
      hdr: 2,
      born: 0,
      life: 0.3,
    }));
  }

  /** Number of currently alive sparks (used by 10-figure density budget throttling). */
  get liveCount(): number {
    return this.activeCount;
  }

  emit(
    now: number,
    kind: SparkKind,
    x: number,
    y: number,
    z: number,
    vx: number,
    vy: number,
    vz: number,
    hex: number,
    size: number,
    life: number,
    hdr = 2.1,
    opts?: { gravity?: number; drag?: number; stretch?: number; rot?: number; vRot?: number },
  ): void {
    const s = this.pool[this.cursor++ % CAPACITY];
    this.tmpC.setHex(hex);
    s.active = true;
    s.kind = kind;
    s.x = x;
    s.y = y;
    s.z = z;
    s.vx = vx;
    s.vy = vy;
    s.vz = vz;
    s.gravity = opts?.gravity ?? (kind === SparkKind.Ember ? -1.4 : kind === SparkKind.StarFlare ? 0 : 7.5);
    s.drag = opts?.drag ?? (kind === SparkKind.Ember ? 1.8 : 2.6);
    s.size = size;
    s.stretch = opts?.stretch ?? (kind === SparkKind.Streak ? 3.8 : 1.0);
    s.rot = opts?.rot ?? Math.random() * Math.PI * 2;
    s.vRot = opts?.vRot ?? (kind === SparkKind.Diamond ? (Math.random() - 0.5) * 9 : 0);
    s.r = this.tmpC.r;
    s.g = this.tmpC.g;
    s.b = this.tmpC.b;
    s.hdr = hdr;
    s.born = now;
    s.life = Math.max(0.04, life);
  }

  /** Convenience burst of velocity streaks + diamond shards spraying radially or directionally. */
  burst(
    now: number,
    x: number,
    y: number,
    z: number,
    teamHex: number,
    accentHex: number,
    count: number,
    speed: number,
    dir?: { x: number; y: number; z: number; coneSpread?: number },
    sizeScale = 1,
    hdr = 2.3,
  ): void {
    for (let i = 0; i < count; i++) {
      let dx: number, dy: number, dz: number;
      if (dir) {
        const sp = dir.coneSpread ?? 0.65;
        dx = dir.x + (Math.random() - 0.5) * 2 * sp;
        dy = dir.y + (Math.random() - 0.3) * 1.4 * sp;
        dz = dir.z + (Math.random() - 0.5) * 2 * sp;
      } else {
        const a = Math.random() * Math.PI * 2;
        const elev = 0.15 + Math.random() * 0.85;
        dx = Math.cos(a);
        dy = elev;
        dz = Math.sin(a);
      }
      const l = Math.hypot(dx, dy, dz) || 1;
      const spd = speed * (0.48 + Math.random() * 0.78);
      const isDiamond = i % 3 === 0;
      const hex = i % 9 === 0 ? 0xfff3e2 : i % 3 === 0 ? accentHex : teamHex;
      this.emit(
        now,
        isDiamond ? SparkKind.Diamond : SparkKind.Streak,
        x + (Math.random() - 0.5) * 0.18,
        y + (Math.random() - 0.5) * 0.14,
        z + (Math.random() - 0.5) * 0.18,
        (dx / l) * spd,
        (dy / l) * spd,
        (dz / l) * spd,
        hex,
        (isDiamond ? 0.13 + Math.random() * 0.10 : 0.08 + Math.random() * 0.06) * sizeScale,
        (isDiamond ? 0.34 + Math.random() * 0.24 : 0.20 + Math.random() * 0.18),
        hdr,
        { stretch: isDiamond ? 1.0 : 3.2 + Math.random() * 2.4 },
      );
    }
  }

  /** Spawns buoyant glowing micro-diamond embers hovering & rising after an ability completes. */
  embers(
    now: number,
    x: number,
    z: number,
    radius: number,
    teamHex: number,
    accentHex: number,
    count: number,
    life = 1.05,
    baseY = 0.18,
  ): void {
    for (let i = 0; i < count; i++) {
      const a = Math.random() * Math.PI * 2;
      const rr = Math.sqrt(Math.random()) * radius;
      const hex = i % 3 === 0 ? accentHex : i % 5 === 0 ? 0xfff2dd : teamHex;
      this.emit(
        now,
        SparkKind.Ember,
        x + Math.cos(a) * rr,
        baseY + Math.random() * 0.55,
        z + Math.sin(a) * rr,
        (Math.random() - 0.5) * 0.65,
        0.55 + Math.random() * 0.95,
        (Math.random() - 0.5) * 0.65,
        hex,
        0.08 + Math.random() * 0.09,
        life * (0.7 + Math.random() * 0.55),
        2.0,
        { gravity: -0.65, drag: 1.5 },
      );
    }
  }

  /** Spawns a blinding 4-point anime star-flare at the exact impact point. */
  starFlare(now: number, x: number, y: number, z: number, hex: number, size: number, life = 0.16, hdr = 3.2): void {
    this.emit(now, SparkKind.StarFlare, x, y, z, 0, 0, 0, hex, size, life, hdr, {
      gravity: 0,
      drag: 0,
      rot: (Math.random() - 0.5) * 0.45,
      vRot: 1.4,
    });
  }

  update(now: number, dt: number, camera: THREE.Camera): void {
    camera.matrixWorld.extractBasis(this.camRight, this.camUp, this.vToCam);
    const camPos = camera.position;
    let out = 0;

    for (let i = 0; i < CAPACITY; i++) {
      const s = this.pool[i];
      if (!s.active) continue;
      const age = (now - s.born) / s.life;
      if (age >= 1 || now - s.born < -CLOCK_SLACK) {
        s.active = false;
        continue;
      }
      const step = Math.min(dt, 0.05);
      const damp = Math.exp(-s.drag * step);
      s.vx *= damp;
      s.vy = (s.vy - s.gravity * step) * damp;
      s.vz *= damp;
      s.x += s.vx * step;
      s.y += s.vy * step;
      s.z += s.vz * step;
      if (s.y < 0.06 && s.kind !== SparkKind.StarFlare) {
        s.y = 0.06;
        s.vy = Math.abs(s.vy) * 0.28;
        s.vx *= 0.65;
        s.vz *= 0.65;
      }
      s.rot += s.vRot * step;

      const t = Math.max(0, age);
      const scale =
        s.kind === SparkKind.StarFlare
          ? s.size * (0.45 + 0.95 * Math.sin(Math.min(1, t * 2.2) * Math.PI * 0.5)) * (1 - t * 0.35)
          : s.size * (1 - t * 0.45);

      this.aPos.setXYZ(out, s.x, s.y, s.z);
      if (s.kind === SparkKind.Streak) {
        this.vDir.set(s.vx, s.vy, s.vz);
        const speedLen = this.vDir.length();
        if (speedLen > 0.05) this.vDir.divideScalar(speedLen);
        else this.vDir.copy(this.camRight);
        this.vToCam.set(camPos.x - s.x, camPos.y - s.y, camPos.z - s.z).normalize();
        this.vSide.crossVectors(this.vDir, this.vToCam);
        if (this.vSide.lengthSq() < 1e-5) this.vSide.copy(this.camUp);
        else this.vSide.normalize();
        const len = Math.max(scale * 1.4, scale * s.stretch * Math.min(1.6, 0.4 + speedLen * 0.11));
        this.aAxisX.setXYZ(out, this.vDir.x * len, this.vDir.y * len, this.vDir.z * len);
        this.aAxisY.setXYZ(out, this.vSide.x * scale, this.vSide.y * scale, this.vSide.z * scale);
      } else {
        const cs = Math.cos(s.rot) * scale;
        const sn = Math.sin(s.rot) * scale;
        const rx = this.camRight.x, ry = this.camRight.y, rz = this.camRight.z;
        const ux = this.camUp.x, uy = this.camUp.y, uz = this.camUp.z;
        this.aAxisX.setXYZ(out, rx * cs + ux * sn, ry * cs + uy * sn, rz * cs + uz * sn);
        this.aAxisY.setXYZ(out, -rx * sn + ux * cs, -ry * sn + uy * cs, -rz * sn + uz * cs);
      }

      this.aColor.setXYZW(out, s.r * s.hdr, s.g * s.hdr, s.b * s.hdr, 1.0);
      this.aParams.setXYZW(out, s.kind, t, 0, 0);
      out++;
    }

    this.activeCount = out;
    this.mesh.count = out;
    this.mesh.visible = out > 0;
    if (out > 0) {
      const n3 = out * 3;
      const n4 = out * 4;
      for (const a of [this.aPos, this.aAxisX, this.aAxisY]) {
        a.clearUpdateRanges();
        a.addUpdateRange(0, n3);
        a.needsUpdate = true;
      }
      for (const a of [this.aColor, this.aParams]) {
        a.clearUpdateRanges();
        a.addUpdateRange(0, n4);
        a.needsUpdate = true;
      }
    }
  }

  clear(): void {
    for (const s of this.pool) s.active = false;
    this.activeCount = 0;
    this.mesh.count = 0;
    this.mesh.visible = false;
  }

  dispose(): void {
    this.mesh.removeFromParent();
    this.mesh.geometry.dispose();
    (this.mesh.material as THREE.Material).dispose();
  }
}
