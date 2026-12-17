// Program effects on the ground as flat vector holograms (spec v3, section 9): shape shows geometry, pattern shows
// damage type, colour shows team. Immediate mode: the game calls begin(), draw() for everything it wants to show
// this frame, then end(). Each item is one instance of a unit quad; the shape, outline, tick marks and pattern are
// drawn as a distance field in the fragment shader. The warning buffer also supplies the thin rim across a casualty.
import * as THREE from "three";
import { HOLO_FRAGMENT, HOLO_VERTEX } from "./holoPatterns.ts";

export type HoloLook = "kinetic" | "tech" | "override" | "none";
export type HoloShape =
  /** A skillshot path from (x, y) along the unit direction (dx, dy): rectangle of `width` with an arrow head at the end. */
  | { kind: "line"; x: number; y: number; dx: number; dy: number; length: number; width: number }
  /** A sector with its apex at (x, y), opening `angle` degrees around (dx, dy), radius `range`. */
  | { kind: "cone"; x: number; y: number; dx: number; dy: number; range: number; angle: number }
  | { kind: "circle"; x: number; y: number; radius: number }
  /** Area around the caster: a ring band from inner to outer. */
  | { kind: "ring"; x: number; y: number; inner: number; outer: number }
  /** Target marker on a unit: corner brackets / reticle around a unit of `radius`. */
  | { kind: "target"; x: number; y: number; radius: number }
  /** Thin outline of a maximum cast range around the caster (no fill). */
  | { kind: "range"; x: number; y: number; radius: number }
  /** A travelling Program shot: a short bright bolt of `width` pointing along (dx, dy). */
  | { kind: "bolt"; x: number; y: number; dx: number; dy: number; width: number; height?: number; travel?: number }
  /** A shield around a unit: hexagonal bubble outline of `radius`. */
  | { kind: "shield"; x: number; y: number; radius: number };

export interface HoloStyle {
  /** Team colour. */
  color: number;
  /** Pattern: the damage type, or "none" for shields, heals, buffs and movement. */
  look: HoloLook;
  /** 0..1 overall strength; preview while aiming ~0.55, live zones ~0.7, flash on commit 1. */
  opacity?: number;
  /** Enemy announcement aimed at you: dark halo, thicker pulsing outline, edges marching inwards, drawn above the rest. */
  warn?: boolean;
  /** Fill progress 0..1 for telegraphs: an inner shape grows to the outline; target brackets close in. */
  progress?: number;
  /** Aim preview that is out of range or blocked: grey, dashed outline. */
  invalid?: boolean;
}

/** Floats per instance: iPos, iBox, iDim, iCol, iMode (see holoPatterns.ts). */
const STRIDE = 20;
const KIND = { line: 0, cone: 1, circle: 2, ring: 3, target: 4, range: 5, bolt: 6, shield: 7 } as const;
const LOOK: Record<HoloLook, number> = { kinetic: 0, tech: 1, override: 2, none: 3 };
/** Room around a shape for its ticks, glow and the warning halo, in metres. */
const MARGIN = 0.75;
const FLASH_MS = 250;
/** Shader time wraps so that pattern coordinates keep their float precision in long sessions. */
const TIME_WRAP_S = 600;

/** A shape reduced to what the shader needs: local frame, parameters and quad. */
interface Item {
  kind: number;
  x: number;
  y: number;
  dx: number;
  dy: number;
  p0: number;
  p1: number;
  p2: number;
  u0: number;
  v0: number;
  u1: number;
  v1: number;
}

interface Flash {
  item: Item;
  color: number;
  look: number;
  opacity: number;
  flags: number;
  progress: number;
  born: number;
}

const newItem = (): Item => ({ kind: 0, x: 0, y: 0, dx: 1, dy: 0, p0: 0, p1: 0, p2: 0, u0: 0, v0: 0, u1: 0, v1: 0 });

function copyItem(from: Item, to: Item): void {
  to.kind = from.kind;
  to.x = from.x;
  to.y = from.y;
  to.dx = from.dx;
  to.dy = from.dy;
  to.p0 = from.p0;
  to.p1 = from.p1;
  to.p2 = from.p2;
  to.u0 = from.u0;
  to.v0 = from.v0;
  to.u1 = from.u1;
  to.v1 = from.v1;
}

function direction(it: Item, dx: number, dy: number): void {
  const l = Math.hypot(dx, dy);
  if (l > 1e-6 && Number.isFinite(l)) {
    it.dx = dx / l;
    it.dy = dy / l;
  } else {
    it.dx = 1;
    it.dy = 0;
  }
}

function square(it: Item, half: number): void {
  it.u0 = -half;
  it.v0 = -half;
  it.u1 = half;
  it.v1 = half;
}

/** Fills `it` from a shape; false for shapes that cannot be drawn (non-finite position). */
function prepare(s: HoloShape, it: Item): boolean {
  if (!Number.isFinite(s.x) || !Number.isFinite(s.y)) return false;
  it.x = s.x;
  it.y = s.y;
  it.dx = 1;
  it.dy = 0;
  it.p1 = 0;
  it.p2 = 0;
  switch (s.kind) {
    case "line": {
      const len = Math.max(0.1, s.length);
      const w2 = Math.max(0.03, s.width / 2);
      it.kind = KIND.line;
      direction(it, s.dx, s.dy);
      it.p0 = len;
      it.p1 = w2;
      it.p2 = Math.min(w2 * 1.6, len * 0.35);
      it.u0 = -MARGIN;
      it.u1 = len + MARGIN;
      it.v0 = -(w2 + MARGIN);
      it.v1 = w2 + MARGIN;
      return true;
    }
    case "cone": {
      const r = Math.max(0.1, s.range);
      if (s.angle >= 359.5) {
        it.kind = KIND.circle;
        it.p0 = r;
        square(it, r + MARGIN);
        return true;
      }
      const half = (Math.max(1, s.angle) * Math.PI) / 360;
      const sin = Math.sin(half);
      const cos = Math.cos(half);
      it.kind = KIND.cone;
      direction(it, s.dx, s.dy);
      it.p0 = r;
      it.p1 = sin;
      it.p2 = cos;
      it.u0 = Math.min(0, r * cos) - MARGIN;
      it.u1 = r + MARGIN;
      const v = (cos < 0 ? r : r * sin) + MARGIN;
      it.v0 = -v;
      it.v1 = v;
      return true;
    }
    case "circle":
      it.kind = KIND.circle;
      it.p0 = Math.max(0.05, s.radius);
      square(it, it.p0 + MARGIN);
      return true;
    case "ring": {
      const inner = Math.max(0, Math.min(s.inner, s.outer));
      const outer = Math.max(inner + 0.05, s.outer);
      it.kind = KIND.ring;
      it.p0 = inner;
      it.p1 = outer;
      square(it, outer + MARGIN);
      return true;
    }
    case "target":
      it.kind = KIND.target;
      it.p0 = Math.max(0.1, s.radius);
      // Brackets start 1.8 times wider while a progress runs.
      square(it, (it.p0 + 0.32) * 1.8 + 0.35);
      return true;
    case "range":
      it.kind = KIND.range;
      it.p0 = Math.max(0.2, s.radius);
      square(it, it.p0 + 0.35);
      return true;
    case "bolt": {
      const w2 = Math.max(0.04, s.width / 2);
      it.kind = KIND.bolt;
      direction(it, s.dx, s.dy);
      it.p2 = Math.max(0, (s.height ?? 0.1) - 0.1);
      it.p0 = Math.min(0.55 + w2 * 2.5, 0.12 + (s.travel ?? Infinity));
      it.p1 = w2;
      it.u0 = -it.p0 - 0.4;
      it.u1 = w2 * 2.2 + 0.4;
      it.v0 = -(w2 + 0.45);
      it.v1 = w2 + 0.45;
      return true;
    }
    case "shield":
      it.kind = KIND.shield;
      it.p0 = Math.max(0.1, s.radius);
      square(it, it.p0 * 1.1547 + 0.4);
      return true;
  }
}

/** One instanced mesh: a growable interleaved buffer of instances over a unit quad. */
class Layer {
  readonly mesh: THREE.Mesh<THREE.InstancedBufferGeometry, THREE.ShaderMaterial>;
  data: Float32Array;
  count = 0;
  private buffer: THREE.InstancedInterleavedBuffer;

  constructor(material: THREE.ShaderMaterial, renderOrder: number, height: number, capacity: number) {
    this.data = new Float32Array(capacity * STRIDE);
    this.buffer = this.makeBuffer();
    this.mesh = new THREE.Mesh(this.makeGeometry(), material);
    this.mesh.position.y = height;
    this.mesh.renderOrder = renderOrder;
    this.mesh.frustumCulled = false;
    this.mesh.visible = false;
    this.mesh.matrixAutoUpdate = false;
    this.mesh.updateMatrix();
  }

  private makeBuffer(): THREE.InstancedInterleavedBuffer {
    const b = new THREE.InstancedInterleavedBuffer(this.data, STRIDE, 1);
    b.setUsage(THREE.DynamicDrawUsage);
    return b;
  }

  private makeGeometry(): THREE.InstancedBufferGeometry {
    // Each geometry owns its quad: disposing one on growth must not free buffers another layer still draws from.
    const g = new THREE.InstancedBufferGeometry();
    g.setIndex([0, 1, 2, 2, 1, 3]);
    g.setAttribute("position", new THREE.Float32BufferAttribute([0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0], 3));
    const names = ["iPos", "iBox", "iDim", "iCol", "iMode"];
    for (let i = 0; i < names.length; i++) g.setAttribute(names[i], new THREE.InterleavedBufferAttribute(this.buffer, 4, i * 4));
    g.instanceCount = 0;
    return g;
  }

  /** Float offset of a fresh instance slot. */
  slot(): number {
    if ((this.count + 1) * STRIDE > this.data.length) this.grow();
    return this.count++ * STRIDE;
  }

  private grow(): void {
    const data = new Float32Array(this.data.length * 2);
    data.set(this.data);
    this.data = data;
    this.buffer = this.makeBuffer();
    const old = this.mesh.geometry;
    this.mesh.geometry = this.makeGeometry();
    old.dispose();
  }

  upload(): void {
    this.mesh.visible = this.count > 0;
    this.mesh.geometry.instanceCount = this.count;
    if (this.count === 0) return;
    this.buffer.clearUpdateRanges();
    this.buffer.addUpdateRange(0, this.count * STRIDE);
    this.buffer.needsUpdate = true;
  }

  dispose(): void {
    this.mesh.geometry.dispose();
  }
}

export class Holograms {
  private readonly scene: THREE.Scene;
  private readonly material: THREE.ShaderMaterial;
  private readonly range: Layer;
  private readonly zone: Layer;
  private readonly mark: Layer;
  private readonly warn: Layer;
  private readonly fallenRim: THREE.Mesh<THREE.InstancedBufferGeometry, THREE.ShaderMaterial>;
  private readonly layers: Layer[];
  private readonly flashes: Flash[] = [];
  private flashCount = 0;
  private readonly scratch = newItem();
  private readonly color = new THREE.Color();

  constructor(scene: THREE.Scene) {
    this.scene = scene;
    this.material = new THREE.ShaderMaterial({
      uniforms: { uTime: { value: 0 } },
      vertexShader: HOLO_VERTEX,
      fragmentShader: HOLO_FRAGMENT,
      transparent: true,
      depthWrite: false,
      side: THREE.DoubleSide,
    });
    // Ranges under zones, unit marks (targets, shields, bolts) above them, enemy warnings above everything on the ground.
    this.range = new Layer(this.material, 4, 0.07, 16);
    this.zone = new Layer(this.material, 4.5, 0.05, 64);
    this.mark = new Layer(this.material, 5.5, 0.1, 64);
    this.warn = new Layer(this.material, 8, 0.09, 16);
    const rimMaterial = this.material.clone();
    rimMaterial.uniforms.uTime = this.material.uniforms.uTime;
    rimMaterial.defines = { FALLEN_RIM: 1 };
    rimMaterial.depthTest = false;
    rimMaterial.stencilWrite = true;
    rimMaterial.stencilRef = 1;
    rimMaterial.stencilFunc = THREE.EqualStencilFunc;
    rimMaterial.stencilWriteMask = 0;
    this.fallenRim = new THREE.Mesh(this.warn.mesh.geometry, rimMaterial);
    this.fallenRim.position.copy(this.warn.mesh.position);
    this.fallenRim.frustumCulled = false;
    this.fallenRim.visible = false;
    this.fallenRim.renderOrder = 8.1;
    scene.add(this.fallenRim);
    this.layers = [this.range, this.zone, this.mark, this.warn];
    for (const l of this.layers) scene.add(l.mesh);
  }

  /** Starts a frame: everything drawn in the previous one is dropped. */
  begin(): void {
    for (const l of this.layers) l.count = 0;
  }

  draw(shape: HoloShape, style: HoloStyle): void {
    if (!prepare(shape, this.scratch)) return;
    this.put(this.scratch, style.color, LOOK[style.look] ?? 3, style.opacity ?? 0.7, flagsOf(style), progressOf(style), 0);
  }

  /** A short flash (~250 ms) of a shape that outlives the frame: confirmation that a cast was sent. */
  flash(shape: HoloShape, style: HoloStyle, nowMs: number): void {
    if (!prepare(shape, this.scratch)) return;
    if (this.flashCount === this.flashes.length) {
      this.flashes.push({ item: newItem(), color: 0, look: 0, opacity: 1, flags: 0, progress: -1, born: 0 });
    }
    const f = this.flashes[this.flashCount++];
    copyItem(this.scratch, f.item);
    f.color = style.color;
    f.look = LOOK[style.look] ?? 3;
    f.opacity = style.opacity ?? 1;
    f.flags = flagsOf(style);
    f.progress = progressOf(style);
    f.born = nowMs;
  }

  /** Ends the frame: adds the running flashes, uploads the instances, hides empty layers, advances the animation. */
  end(nowMs: number, hasFallenOperative = false): void {
    for (let i = this.flashCount - 1; i >= 0; i--) {
      const f = this.flashes[i];
      const age = (nowMs - f.born) / FLASH_MS;
      if (age >= 1) {
        // Swap with the last live flash; the record stays in the pool.
        const last = this.flashes[--this.flashCount];
        this.flashes[this.flashCount] = f;
        this.flashes[i] = last;
        continue;
      }
      const k = 1 - Math.max(0, age);
      this.put(f.item, f.color, f.look, f.opacity * Math.pow(k, 0.7), f.flags, f.progress, k);
    }
    for (const l of this.layers) l.upload();
    this.fallenRim.geometry = this.warn.mesh.geometry;
    this.fallenRim.visible = hasFallenOperative && this.warn.count > 0;
    this.material.uniforms.uTime.value = (nowMs / 1000) % TIME_WRAP_S;
  }

  /** Number of items drawn in the last frame, flashes included. */
  get size(): number {
    return this.range.count + this.zone.count + this.mark.count + this.warn.count;
  }

  dispose(): void {
    this.fallenRim.removeFromParent();
    this.fallenRim.material.dispose();
    for (const l of this.layers) {
      this.scene.remove(l.mesh);
      l.dispose();
    }
    this.material.dispose();
    this.flashCount = 0;
    this.flashes.length = 0;
  }

  private put(it: Item, color: number, look: number, opacity: number, flags: number, progress: number, flash: number): void {
    const layer = flags & 1 ? this.warn : it.kind === KIND.range ? this.range : it.kind >= KIND.target ? this.mark : this.zone;
    const o = layer.slot();
    const a = layer.data;
    this.color.setHex(color);
    a[o] = it.x;
    a[o + 1] = it.y;
    a[o + 2] = it.dx;
    a[o + 3] = it.dy;
    a[o + 4] = it.u0;
    a[o + 5] = it.v0;
    a[o + 6] = it.u1;
    a[o + 7] = it.v1;
    a[o + 8] = it.p0;
    a[o + 9] = it.p1;
    a[o + 10] = it.p2;
    a[o + 11] = 0;
    a[o + 12] = this.color.r;
    a[o + 13] = this.color.g;
    a[o + 14] = this.color.b;
    a[o + 15] = Math.max(0, Math.min(1, opacity));
    a[o + 16] = it.kind + 8 * look;
    a[o + 17] = progress;
    a[o + 18] = flags;
    a[o + 19] = flash;
  }
}

function flagsOf(style: HoloStyle): number {
  return (style.warn ? 1 : 0) | (style.invalid ? 2 : 0);
}

function progressOf(style: HoloStyle): number {
  const p = style.progress;
  return p === undefined || !Number.isFinite(p) ? -1 : Math.max(0, Math.min(1, p));
}
