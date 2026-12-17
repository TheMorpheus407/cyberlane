// Transient world effects share one instanced draw. Impact geometry follows the
// delivery, while the visible source supplies its colour.
import { objectiveBurst, type ObjectiveBody } from "./objectiveBurst.ts";
import type { HitScale, Delivery } from "./hitFeedbackModel.ts";
import * as THREE from "three";
import { Shape, Axes, type Particle } from "./vfxParticle.ts";
import { VERT, FRAG } from "./vfxShaders.ts";
import { POWER_DOWN } from "./vfxElimination.ts";
import { figureFxOf } from "./figureFx/catalog.ts";
import type { CastKind } from "./figureFx/types.ts";

const CAPACITY = 640;

const GOLD = 0xffd34d;
const COOL = 0xdcefff;

export class Vfx {
  private readonly mesh: THREE.InstancedMesh;
  private readonly aPos: THREE.InstancedBufferAttribute;
  private readonly aAxisX: THREE.InstancedBufferAttribute;
  private readonly aAxisY: THREE.InstancedBufferAttribute;
  private readonly aColor: THREE.InstancedBufferAttribute;
  private readonly aParams: THREE.InstancedBufferAttribute;
  private readonly live: Particle[] = [];
  /** Tracers drawn this frame only (one per shot in flight). */
  private readonly trails: Particle[] = [];
  /** Pre-allocated single-frame charge glows (zero allocation per frame). */
  private readonly chargePool: Particle[] = Array.from({ length: 12 }, () => ({
    shape: Shape.ChargeGlow, axes: Axes.Billboard, x: 0, h: 0, y: 0, vh: 0, size: 0.5, grow: 1, tall: 0, rot: 0, dx: 1, dy: 0, color: 0xffffff, alpha: 0.92, born: 0, life: 1, seed: 0, extra: 0, delay: 0,
  }));
  private chargeCount = 0;
  private readonly lastTrail = new Map<number, { x: number; h: number; y: number; dx: number; dh: number; dy: number; seen: number }>();
  private stamp = 0;
  private now = 0;
  private readonly c = new THREE.Color();
  private readonly right = new THREE.Vector3();
  private readonly up = new THREE.Vector3();
  private readonly toCam = new THREE.Vector3();
  private readonly v = new THREE.Vector3();
  /** How many effects were started, by kind (the look pass's report and tests). */
  readonly counts: Record<string, number> = {};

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
    const mat = new THREE.ShaderMaterial({ vertexShader: VERT, fragmentShader: FRAG, transparent: true, depthWrite: false, side: THREE.DoubleSide });
    this.mesh = new THREE.InstancedMesh(geo, mat, CAPACITY);
    this.mesh.frustumCulled = false;
    this.mesh.count = 0;
    this.mesh.visible = false;
    this.mesh.matrixAutoUpdate = false;
    this.mesh.matrixWorldAutoUpdate = false;
    this.mesh.updateMatrix();
    this.mesh.renderOrder = 7;
    scene.add(this.mesh);
  }

  private note(kind: string): void {
    this.counts[kind] = (this.counts[kind] ?? 0) + 1;
  }

  private add(p: Partial<Particle> & { shape: Shape; x: number; y: number; size: number; color: number; life: number }): void {
    if (this.live.length >= CAPACITY - 80) this.live.shift();
    this.live.push({ axes: Axes.Ground, h: 0.07, vh: 0, grow: 1, tall: 0, rot: 0, dx: 1, dy: 0, alpha: 1, born: this.now, seed: Math.random(), extra: 0, delay: 0, ...p });
  }

  muzzle(x: number, h: number, y: number, dx: number, dy: number, color: number, scale = 1, dh = 0): void {
    this.note("muzzle");
    const length = Math.hypot(dx, dh, dy) || 1;
    const radius = 0.28 * scale;
    // Sample the gas plume in world space so its pitch follows the bolt out of the bore.
    for (let i = 0; i < 3; i++) {
      const distance = radius * (0.2 + i * 0.48);
      this.add({ shape: Shape.Glow, axes: Axes.Billboard, x: x + dx / length * distance,
        h: h + dh / length * distance, y: y + dy / length * distance, size: radius * (1 - i * 0.2),
        color: i ? color : 0xfff3d1, life: 0.052, alpha: 1 - i * 0.13 });
    }
  }

  contact(x: number, h: number, y: number, dx: number, dy: number, color: number, hit: HitScale, delivery: Delivery, shield: boolean, armour = false): void {
    const {size, alpha, life} = hit;
    this.add({ shape: Shape.Glow, axes: Axes.Billboard, x, h, y, size: size * (armour ? 0.4 : 0.3),
      color: shield ? 0x94ddff : color, alpha, life: 0.055 });
    this.add({ shape: Shape.Splinters, axes: Axes.Along, x: x + dx*size*0.74, y: y + dy*size*0.74, h, dx, dy, size, tall: size * 0.70,
      alpha, color, life: Math.min(life, 0.13), extra: delivery === "area" ? 0.8 : 0.5 });
  }

  /** Operative-specific muzzle burst at the bone that actually fires, paired with a crisp directional flash. */
  figureMuzzle(figureId: string | null, x: number, h: number, y: number, dx: number, dy: number, color: number, secondary?: { x: number; h: number; y: number } | null): void {
    const profile = figureFxOf(figureId);
    if (!profile) {
      this.muzzle(x, h, y, dx, dy, color);
      return;
    }
    this.note(`muzzle:${profile.id}`);
    const spec = profile.muzzleBurst;
    this.muzzle(x, h, y, dx, dy, color, spec.scale);
    if (secondary && spec.secondaryBurst) this.muzzle(secondary.x, secondary.h, secondary.y, dx, dy, profile.accentHex, spec.scale * 0.7);
  }

  /** Operative-specific cast release accent for one of the six Program shapes. */
  figureCastBurst(figureId: string | null, castKind: CastKind, x: number, h: number, y: number, color: number): void {
    const profile = figureFxOf(figureId);
    if (!profile) return;
    const spec = profile.casts[castKind];
    this.note(`cast:${profile.id}:${castKind}`);
    this.add({ shape: Shape.Glow, axes: Axes.Billboard, x, h, y, size: 0.78 * spec.burstScale,
      color, life: spec.life, grow: 1.25 });
  }

  /** Single-frame glow drawn directly on a charged weapon muzzle bone (reuses Vfx's instanced draw, zero allocation). */
  chargePulse(x: number, h: number, y: number, color: number, scale: number, level: number): void {
    if (this.chargeCount >= this.chargePool.length) return;
    const p = this.chargePool[this.chargeCount++];
    p.x = x;
    p.h = h;
    p.y = y;
    p.size = 0.27 * Math.min(1.8, scale) * (0.70 + 0.50 * level);
    p.color = color;
    p.born = this.now;
    p.seed = this.now;
    p.extra = level;
  }

  castStreak(x: number, h: number, y: number, dx: number, dy: number, length: number, color: number): void {
    const half = length / 2;
    this.trails.push({ shape: Shape.Streak, axes: Axes.Along, x: x-dx*half, h, y: y-dy*half, dx, dy,
      vh: 0, size: half, grow: 1, tall: 0.13, rot: 0, color, alpha: 1, born: this.now, life: 1, seed: 0, extra: 0, delay: 0 });
  }

  /** A Drone or neutral goes down: smoke and splinters. */
  unitDeath(x: number, y: number, color: number, radius: number): void {
    this.note("unitDeath");
    const size = Math.min(1, Math.max(0.85, radius));
    this.add({ shape: Shape.Smoke, axes: Axes.Billboard, x, h: size, y, size, grow: 1.7,
      vh: 0.95, color: 0xab9a91, life: 0.42, alpha: 0.65 });
    this.add({ shape: Shape.Shards, axes: Axes.Billboard, x, h: size, y, size, color, life: 0.19, extra: 5 });
  }

  /** Flakes leave the gear at contact while the Op's own light follows the falling mesh. */
  operativeDeath(x: number, y: number, color: number, shoulder?: THREE.Object3D): void {
    this.note("operativeDeath");
    const origin = shoulder?.getWorldPosition(this.v) ?? this.v.set(x, 1.25, y);
    this.add({ shape: Shape.GearFlakes, axes: Axes.Billboard, x: origin.x, h: origin.y, y: origin.z,
      size: 0.93, tall: 0.64, color, life: POWER_DOWN, realStart: performance.now() / 1000 });
  }

  /** An Operative comes back: a scan column that rises, a ring that closes onto the spot. */
  respawn(x: number, y: number, color: number): void {
    this.note("respawn");
    this.add({ shape: Shape.Column, axes: Axes.Billboard, x, h: 2.0, y, size: 0.8, tall: 2.0, color, life: 0.9, extra: 1 });
    this.add({ shape: Shape.Ring, x, y, size: 1.9, color, life: 0.6, extra: 0.9, grow: 0.5 });
    this.add({ shape: Shape.Ring, x, y, size: 1.4, color: 0xffffff, life: 0.5, extra: 0.3, delay: 0.25, alpha: 0.8 });
  }

  fracture(x: number, y: number): void {
    this.add({ shape: Shape.Shards, axes: Axes.Billboard, x, y, h: 2.8, size: 1.2, color: 0xffbd7e, life: 0.14, extra: 4 });
    this.add({ shape: Shape.Smoke, axes: Axes.Billboard, x, y, h: 2.4, vh: 1.1, size: 0.9,
      grow: 1.7, color: 0x8d8582, alpha: 0.7, life: 0.36 });
  }

  objective(kind: ObjectiveBody, x: number, y: number, color: number, radius: number, reduced: boolean): void {
    this.note(kind === "gate" ? "structureDown" : kind === "core" || kind === "node" ? "structureDestroyed" : kind);
    objectiveBurst(kind, x, y, color, radius, reduced, p => this.add(p));
  }

  /** A Gate is back: a column that rises and two rings that open. */
  maceContact(x: number, y: number): void {
    this.add({shape:Shape.Pressure, x,y, size:0.98, color:0xddb182, alpha:0.68, life:0.24});
  }

  groundImpact(x: number, y: number, reduced: boolean): void {
    this.note("wreckerLanding");
    this.add({shape:Shape.Pressure, x,y, size:3.4, color:0xb99c82, alpha:0.52, life:0.48});
    for (let i=0; i<(reduced ? 1 : 3); i++) this.add({shape:Shape.Smoke,axes:Axes.Billboard,x:x+(i-1)*0.55,y,h:0.34,
      size:0.76,grow:2.1, vh:0.65,color:0x967f72,life:0.8,alpha:0.48});
  }

  structureOnline(x: number, y: number, color: number, radius: number): void {
    this.note("structureOnline");
    const s = Math.max(3.5, radius * 2.6);
    this.add({ shape: Shape.Column, axes: Axes.Billboard, x, h: 3, y, size: 1.4, tall: 3, color, life: 0.9, extra: 1 });
    this.add({ shape: Shape.Ring, x, y, size: s, color, life: 0.6, extra: 0.2 });
    this.add({ shape: Shape.Ring, x, y, size: s * 1.4, color: 0xffffff, life: 0.7, extra: 0.2, delay: 0.15, alpha: 0.7 });
  }

  /** The Core opens or a structure crosses its damaged mark: one ring in its colour. */
  structurePulse(x: number, y: number, color: number, radius: number): void {
    this.note("structurePulse");
    this.add({ shape: Shape.Ring, x, y, size: Math.max(3, radius * 2.4), color, life: 0.55, extra: 0.3 });
  }

  /** A buff is picked up: cool-white rings rising along the figure. */
  pickup(x: number, y: number): void {
    this.note("pickup");
    for (let i = 0; i < 3; i++) this.add({ shape: Shape.Ring, x, y, h: 0.2, vh: 3.2, size: 0.95 - i * 0.12, color: COOL, life: 0.55, extra: 0.8, delay: i * 0.09, grow: 0.8 });
    this.add({ shape: Shape.Shards, axes: Axes.Billboard, x, h: 1.2, y, size: 1.3, color: COOL, life: 0.4, extra: 8 });
  }

  /** A purchase went through: gold diamonds rising from the Operative, a gold ring at its feet. */
  purchase(x: number, y: number): void {
    this.note("purchase");
    this.add({ shape: Shape.Ring, x, y, size: 1.6, color: GOLD, life: 0.5, extra: 0.3 });
    for (let i = 0; i < 4; i++) this.add({ shape: Shape.Diamond, axes: Axes.Billboard, x: x + (i - 1.5) * 0.36, h: 0.9 + (i % 2) * 0.3, y, vh: 2.2, size: 0.2, color: GOLD, life: 0.6, delay: i * 0.06, extra: i % 2 });
  }

  /** Credits for a last hit: one small gold diamond where the number rises. */
  credits(x: number, y: number): void {
    this.note("credits");
    this.add({ shape: Shape.Diamond, axes: Axes.Billboard, x, h: 1.25, y, vh: 1.3, size: 0.17, color: GOLD, life: 0.5, extra: 1 });
  }

  /**
   * A shot in flight: a tapered tracer behind it, for this frame. `id` is the shot's; the direction comes from where
   * it was drawn last frame, so the tracer follows the drawn path (homing shots curve).
   */
  trail(id: number, x: number, h: number, y: number, color: number, width = 0.11, length = 1.5): void {
    const last = this.lastTrail.get(id);
    if (last) {
      const mx = x - last.x;
      const mh = h - last.h;
      const my = y - last.y;
      const l = Math.hypot(mx, mh, my);
      if (l > 1e-3) {
        last.dx = mx / l;
        last.dh = mh / l;
        last.dy = my / l;
      }
      last.x = x;
      last.h = h;
      last.y = y;
      last.seen = this.stamp;
      if (last.dx !== 0 || last.dy !== 0 || last.dh !== 0) {
        const half = length / 2;
        this.trails.push({ shape: Shape.Streak, axes: Axes.Along, x: x - last.dx * half, h: h - last.dh * half, y: y - last.dy * half, vh: 0, size: half, grow: 1, tall: width, rot: 0, dx: last.dx, dy: last.dy, color, alpha: 0.95, born: this.now, life: 1, seed: last.dh, extra: 0, delay: 0 });
      }
    } else {
      this.lastTrail.set(id, { x, h, y, dx: 0, dh: 0, dy: 0, seen: this.stamp });
    }
  }

  /** How many particles are alive (tests, the report). */
  get alive(): number {
    return this.live.length;
  }

  update(seconds: number, camera: THREE.Camera): void {
    this.now += seconds;
    this.stamp++;
    this.right.set(1, 0, 0).applyQuaternion(camera.quaternion);
    this.up.set(0, 1, 0).applyQuaternion(camera.quaternion);
    let n = 0;
    const write = (p: Particle, t: number): void => {
      if (n >= CAPACITY) return;
      const size = p.size * (1 + (p.grow - 1) * t);
      const h = p.h + p.vh * Math.max(0, this.now - p.born - p.delay);
      this.aPos.setXYZ(n, p.x, h, p.y);
      if (p.axes === Axes.Ground) {
        const c = Math.cos(p.rot) * size;
        const s = Math.sin(p.rot) * size;
        this.aAxisX.setXYZ(n, c, 0, s);
        this.aAxisY.setXYZ(n, s, 0, -c);
      } else if (p.axes === Axes.Billboard) {
        const tall = p.tall > 0 ? p.tall : size;
        this.aAxisX.setXYZ(n, this.right.x * size, this.right.y * size, this.right.z * size);
        this.aAxisY.setXYZ(n, this.up.x * tall, this.up.y * tall, this.up.z * tall);
      } else {
        // Along a direction (p.seed carries the vertical part for tracers): the ribbon's width faces the camera.
        const dh = p.shape === Shape.Streak && p.life === 1 ? p.seed : 0;
        this.v.set(p.dx, dh, p.dy);
        if (this.v.lengthSq() < 1e-8) this.v.set(1, 0, 0);
        this.toCam.copy(camera.position).sub(this.aTmp.set(p.x, h, p.y)).normalize();
        this.aTmp.crossVectors(this.v, this.toCam);
        // Seen end-on the ribbon has no width direction: it takes the camera's right.
        if (this.aTmp.lengthSq() < 1e-8) this.aTmp.copy(this.right);
        this.aTmp.normalize();
        const w = p.tall > 0 ? p.tall : size * 0.4;
        this.aAxisX.setXYZ(n, this.v.x * size, this.v.y * size, this.v.z * size);
        this.aAxisY.setXYZ(n, this.aTmp.x * w, this.aTmp.y * w, this.aTmp.z * w);
      }
      this.c.setHex(p.color);
      this.aColor.setXYZW(n, this.c.r, this.c.g, this.c.b, p.alpha);
      this.aParams.setXYZW(n, p.shape, t, p.seed, p.extra);
      n++;
    };
    const realTime = performance.now() / 1000;
    for (let i = this.live.length - 1; i >= 0; i--) {
      const p = this.live[i];
      const age = Math.max(this.now - p.born, p.realStart === undefined ? 0 : realTime - p.realStart) - p.delay;
      if (age < 0) continue;
      const t = Math.max(0, age - (p.hold ?? 0)) / p.life;
      if (t >= 1) {
        this.live.splice(i, 1);
        continue;
      }
      write(p, t);
    }
    for (const p of this.trails) write(p, 0);
    this.trails.length = 0;
    for (let i = 0; i < this.chargeCount; i++) write(this.chargePool[i], 0);
    this.chargeCount = 0;
    for (const [id, l] of this.lastTrail) if (l.seen < this.stamp - 1) this.lastTrail.delete(id);
    this.mesh.count = n;
    this.mesh.visible = n > 0;
    if (n > 0) {
      for (const a of [this.aPos, this.aAxisX, this.aAxisY, this.aColor, this.aParams]) {
        a.clearUpdateRanges();
        a.addUpdateRange(0, n * a.itemSize);
        a.needsUpdate = true;
      }
    }
  }

  private readonly aTmp = new THREE.Vector3();

  dispose(): void {
    this.mesh.removeFromParent();
    this.mesh.geometry.dispose();
    (this.mesh.material as THREE.Material).dispose();
    this.live.length = 0;
  }
}
