// Drones and neutrals as their models (art/models/<name>), drawn in one instanced draw per model,
// plus one for its ink outline. Every vertex of these models follows exactly one bone (rigid skinning), so the clips
// are baked once at load into a texture of bone matrices (30 frames per second, three texels per bone); an instance
// carries only its place, two frame rows (the clip shown and the one it blends out of), the blend and its light
// power, and the vertex shader reads its bones from the texture. A wave costs no skeleton, no mixer and no draw per
// unit; units outside the view are not written into the batch, so they are neither animated nor drawn. A far
// version of every model (meshoptimizer, 35 % of the triangles over the same vertices) is drawn whenever the camera
// is farther than 15 m, which the game camera always is.
import * as THREE from "three";
import type { GLTF } from "three/examples/jsm/loaders/GLTFLoader.js";
import { MeshoptSimplifier } from "three/examples/jsm/libs/meshopt_simplifier.module.js";
import { enableActorLayer, unregisterActorMesh } from "./render/actorRim.ts";
import { createUnitMaterial, createUnitOutlineMaterial } from "./worldShaders.ts";
import { maxMipLedTexture, smoothedNormals } from "./toon.ts";
import type { UnitClips, UnitPose } from "./unitAnim.ts";

export interface UnitEntry extends UnitClips {
  glb: string;
  label: string;
  kind: string;
  height: number;
  radius: number;
  smooth?: number;
  muzzle?: [number, number, number];
  hover?: number;
}

export const BAKE_FPS = 30;
export const UNIT_LOD_SHARE = 0.35;

export interface UnitTemplate {
  name: string;
  entry: UnitEntry;
  near: THREE.BufferGeometry;
  far: THREE.BufferGeometry;
  boneTex: THREE.DataTexture;
  bones: number;
  /** First row and number of frames of every clip in the bone texture. */
  rows: Record<string, { start: number; frames: number; duration: number; loop: boolean }>;
  base: THREE.Texture;
  led: THREE.Texture;
  triangles: { near: number; far: number };
  /** Share of vertices whose strongest bone weighs less than 0.99 (they are drawn rigid anyway). */
  blended: number;
}

/** The frame row of a clip at a time (fractional between two frames; never past the clip's last frame). */
export function rowOf(t: UnitTemplate | { rows: UnitTemplate["rows"] }, clip: string, time: number): number {
  const r = t.rows[clip] ?? t.rows.idle ?? Object.values(t.rows)[0];
  if (!r) return 0;
  let s = time;
  if (r.loop && r.duration > 0) s = ((s % r.duration) + r.duration) % r.duration;
  const f = Math.max(0, Math.min(r.frames - 1, s * BAKE_FPS));
  return r.start + f;
}

/** Bakes a unit model: rigid bone per vertex, bone matrices of every clip, the far mesh. */
export async function bakeUnit(name: string, entry: UnitEntry, gltf: GLTF): Promise<UnitTemplate> {
  const scene = gltf.scene;
  scene.updateMatrixWorld(true);
  let skinned: THREE.SkinnedMesh | null = null;
  scene.traverse((o) => {
    const m = o as THREE.SkinnedMesh;
    if (m.isSkinnedMesh && !skinned) skinned = m;
  });
  if (!skinned) throw new Error("no skinned mesh");
  const mesh = skinned as THREE.SkinnedMesh;
  const src = mesh.geometry as THREE.BufferGeometry;
  const skeleton = mesh.skeleton;
  const B = skeleton.bones.length;
  const n = src.getAttribute("position").count;
  const si = src.getAttribute("skinIndex") as THREE.BufferAttribute;
  const sw = src.getAttribute("skinWeight") as THREE.BufferAttribute;
  const boneIdx = new Float32Array(n);
  let blended = 0;
  for (let i = 0; i < n; i++) {
    let best = 0;
    let bw = -1;
    for (let k = 0; k < 4; k++) {
      const w = sw.getComponent(i, k);
      if (w > bw) {
        bw = w;
        best = si.getComponent(i, k);
      }
    }
    boneIdx[i] = best;
    if (bw < 0.99) blended++;
  }
  // Bone matrices in the scene's space for every frame of every clip.
  const mixer = new THREE.AnimationMixer(scene);
  const rows: UnitTemplate["rows"] = {};
  const frames: Float32Array[] = [];
  const K = new THREE.Matrix4();
  const boneMat = new THREE.Matrix4();
  const meshWorld = mesh.matrixWorld.clone();
  const loops = entry.clips;
  for (const clip of gltf.animations) {
    const action = mixer.clipAction(clip);
    mixer.stopAllAction();
    action.reset();
    action.play();
    const count = Math.max(2, Math.ceil(clip.duration * BAKE_FPS) + 1);
    rows[clip.name] = { start: frames.length, frames: count, duration: clip.duration, loop: loops[clip.name]?.loop ?? false };
    for (let f = 0; f < count; f++) {
      action.time = Math.min(clip.duration, f / BAKE_FPS);
      mixer.update(0);
      scene.updateMatrixWorld(true);
      const row = new Float32Array(B * 12);
      for (let b = 0; b < B; b++) {
        boneMat.multiplyMatrices(skeleton.bones[b].matrixWorld, skeleton.boneInverses[b]);
        K.copy(meshWorld).multiply(mesh.bindMatrixInverse).multiply(boneMat).multiply(mesh.bindMatrix);
        const e = K.elements;
        // Rows 0..2 of the column-major matrix.
        for (let r = 0; r < 3; r++) {
          row[b * 12 + r * 4] = e[r];
          row[b * 12 + r * 4 + 1] = e[r + 4];
          row[b * 12 + r * 4 + 2] = e[r + 8];
          row[b * 12 + r * 4 + 3] = e[r + 12];
        }
      }
      frames.push(row);
    }
  }
  mixer.stopAllAction();
  mixer.uncacheRoot(scene);
  const texData = new Float32Array(B * 12 * frames.length);
  frames.forEach((r, i) => texData.set(r, i * B * 12));
  const boneTex = new THREE.DataTexture(texData, B * 3, frames.length, THREE.RGBAFormat, THREE.FloatType);
  boneTex.magFilter = THREE.NearestFilter;
  boneTex.minFilter = THREE.NearestFilter;
  boneTex.generateMipmaps = false;
  boneTex.needsUpdate = true;

  const near = new THREE.BufferGeometry();
  near.setAttribute("position", src.getAttribute("position"));
  near.setAttribute("uv", src.getAttribute("uv"));
  near.setAttribute("toonNormal", src.getAttribute("normal"));
  near.setAttribute("outlineNormal", new THREE.BufferAttribute(smoothedNormals(src, 2), 3));
  near.setAttribute("boneIdx", new THREE.BufferAttribute(boneIdx, 1));
  let index = src.index;
  if (!index) {
    const a = new Uint32Array(n);
    for (let i = 0; i < n; i++) a[i] = i;
    index = new THREE.BufferAttribute(a, 1);
  }
  near.setIndex(index);
  const far = new THREE.BufferGeometry();
  for (const [k, a] of Object.entries(near.attributes)) far.setAttribute(k, a);
  far.setIndex(await simplified(near));

  const mat = mesh.material as THREE.MeshStandardMaterial;
  const base = mat.map as THREE.Texture;
  base.colorSpace = THREE.SRGBColorSpace;
  base.anisotropy = 4;
  let led: THREE.Texture;
  if (mat.emissiveMap) {
    led = maxMipLedTexture(mat.emissiveMap.image as ImageBitmap);
    led.flipY = mat.emissiveMap.flipY;
  } else {
    led = new THREE.DataTexture(new Uint8Array([0, 0, 0, 255]), 1, 1);
    led.needsUpdate = true;
  }
  return {
    name,
    entry,
    near,
    far,
    boneTex,
    bones: B,
    rows,
    base,
    led,
    triangles: { near: (near.index?.count ?? 0) / 3, far: (far.index?.count ?? 0) / 3 },
    blended: blended / n,
  };
}

async function simplified(geo: THREE.BufferGeometry): Promise<THREE.BufferAttribute> {
  const index = geo.index as THREE.BufferAttribute;
  if (index.count < 900) return index;
  await MeshoptSimplifier.ready;
  const srcIdx = index.array instanceof Uint32Array ? index.array : new Uint32Array(index.array as ArrayLike<number>);
  const pos = geo.getAttribute("position") as THREE.BufferAttribute;
  const positions = pos.array instanceof Float32Array && pos.itemSize === 3 ? pos.array : Float32Array.from({ length: pos.count * 3 }, (_, i) => pos.getComponent(Math.floor(i / 3), i % 3));
  const target = Math.floor((srcIdx.length * UNIT_LOD_SHARE) / 3) * 3;
  const [out] = MeshoptSimplifier.simplify(srcIdx, positions, 3, target, 0.02, ["LockBorder"]);
  return new THREE.BufferAttribute(out, 1);
}

/** One model's instanced draw: instance data written each frame for the units in view. */
class Batch {
  readonly tpl: UnitTemplate;
  private readonly body: THREE.Mesh;
  private readonly outline: THREE.Mesh;
  private readonly geoNear = new THREE.InstancedBufferGeometry();
  private readonly geoFar = new THREE.InstancedBufferGeometry();
  private cap = 0;
  private pose!: THREE.InstancedBufferAttribute;
  private anim!: THREE.InstancedBufferAttribute;
  private flash!: THREE.InstancedBufferAttribute;
  private team!: THREE.InstancedBufferAttribute;
  count = 0;
  private near = false;

  constructor(scene: THREE.Scene, tpl: UnitTemplate, outlines: boolean) {
    this.tpl = tpl;
    for (const [g, src] of [
      [this.geoNear, tpl.near],
      [this.geoFar, tpl.far],
    ] as const) {
      for (const [k, a] of Object.entries(src.attributes)) g.setAttribute(k, a);
      g.setIndex(src.index);
    }
    this.grow(32);
    const cutaway = tpl.name === "wrecker_mech" || tpl.name === "wrecker" || tpl.name === "relay";
    this.body = new THREE.Mesh(this.geoFar, createUnitMaterial(tpl.base, tpl.led, tpl.boneTex, cutaway));
    this.outline = new THREE.Mesh(this.geoFar, createUnitOutlineMaterial(tpl.boneTex, cutaway));
    for (const m of [this.body, this.outline]) {
      m.frustumCulled = false;
      m.matrixAutoUpdate = false;
      scene.add(m);
    }
    enableActorLayer(this.body);
    this.outline.visible = outlines;
  }

  private grow(cap: number): void {
    const pose = new THREE.InstancedBufferAttribute(new Float32Array(cap * 4), 4);
    const anim = new THREE.InstancedBufferAttribute(new Float32Array(cap * 4), 4);
    // Team colour of the lights (rgb) and the height the model stands at (w).
    const team = new THREE.InstancedBufferAttribute(new Float32Array(cap * 4), 4);
    const flash = new THREE.InstancedBufferAttribute(new Float32Array(cap * 4), 4);
    for (const a of [pose, anim, team, flash]) a.setUsage(THREE.DynamicDrawUsage);
    if (this.cap > 0) {
      flash.array.set(this.flash.array);
      pose.array.set(this.pose.array);
      anim.array.set(this.anim.array);
      team.array.set(this.team.array);
      this.geoNear.dispose();
      this.geoFar.dispose();
    }
    this.flash = flash;
    this.pose = pose;
    this.anim = anim;
    this.team = team;
    this.cap = cap;
    for (const g of [this.geoNear, this.geoFar]) {
      g.setAttribute("iFlash", flash);
      g.setAttribute("iPose", pose);
      g.setAttribute("iAnim", anim);
      g.setAttribute("iTeam", team);
    }
  }

  begin(near: boolean): void {
    this.count = 0;
    if (near !== this.near) {
      this.near = near;
      this.body.geometry = near ? this.geoNear : this.geoFar;
      this.outline.geometry = near ? this.geoNear : this.geoFar;
    }
  }

  push(x: number, z: number, yaw: number, scale: number, p: UnitPose, team: THREE.Color, lift: number, flash: number, sourceColor: THREE.Color): void {
    if (this.count >= this.cap) this.grow(this.cap * 2);
    const i = this.count++;
    this.flash.setXYZW(i, sourceColor.r, sourceColor.g, sourceColor.b, flash);
    const t = this.tpl;
    const pa = this.pose.array as Float32Array;
    pa[i * 4] = x;
    pa[i * 4 + 1] = z;
    pa[i * 4 + 2] = yaw;
    pa[i * 4 + 3] = scale;
    const aa = this.anim.array as Float32Array;
    aa[i * 4] = rowOf(t, p.clip, p.time);
    aa[i * 4 + 1] = p.from ? rowOf(t, p.from, p.fromTime) : aa[i * 4];
    aa[i * 4 + 2] = p.from ? p.mix : 1;
    aa[i * 4 + 3] = p.ledPower;
    const ta = this.team.array as Float32Array;
    ta[i * 4] = team.r;
    ta[i * 4 + 1] = team.g;
    ta[i * 4 + 2] = team.b;
    ta[i * 4 + 3] = lift;
  }

  end(): void {
    for (const g of [this.geoNear, this.geoFar]) g.instanceCount = this.count;
    this.body.visible = this.count > 0;
    this.outline.visible = this.count > 0 && this.outlineOn;
    if (this.count === 0) return;
    for (const a of [this.pose, this.anim, this.team, this.flash]) {
      a.clearUpdateRanges();
      a.addUpdateRange(0, this.count * a.itemSize);
      a.needsUpdate = true;
    }
  }

  outlineOn = true;

  snapshot(): { count: number; pose: number[]; anim: number[]; team: number[] } {
    const n = this.count;
    return {
      count: n,
      pose: Array.from((this.pose.array as Float32Array).slice(0, n * 4)),
      anim: Array.from((this.anim.array as Float32Array).slice(0, n * 4)),
      team: Array.from((this.team.array as Float32Array).slice(0, n * 4)),
    };
  }

  setOutline(on: boolean): void {
    this.outlineOn = on;
  }

  dispose(scene: THREE.Scene): void {
    unregisterActorMesh(this.body);
    for (const m of [this.body, this.outline]) {
      scene.remove(m);
      (m.material as THREE.Material).dispose();
    }
    this.geoNear.dispose();
    this.geoFar.dispose();
  }
}

/** The instanced unit models of a match: one batch per model, filled anew every frame. */
export class UnitModelLayer {
  private readonly scene: THREE.Scene;
  private readonly batches = new Map<string, Batch>();
  private near = false;
  private readonly outlines: boolean;
  /** Instances drawn and units skipped (outside the view) in the last frame. */
  readonly frame = { drawn: 0, skipped: 0 };

  constructor(scene: THREE.Scene, outlines: boolean) {
    this.scene = scene;
    this.outlines = outlines;
  }

  private batch(tpl: UnitTemplate): Batch {
    let b = this.batches.get(tpl.name);
    if (!b) {
      b = new Batch(this.scene, tpl, this.outlines);
      b.begin(this.near);
      b.setOutline(this.outlines);
      this.batches.set(tpl.name, b);
    }
    return b;
  }

  begin(near: boolean): void {
    this.frame.drawn = 0;
    this.near = near;
    this.frame.skipped = 0;
    for (const b of this.batches.values()) b.begin(near);
  }

  draw(tpl: UnitTemplate, x: number, z: number, yaw: number, scale: number, pose: UnitPose, team: THREE.Color, lift = 0, flash = 0, sourceColor = team): void {
    this.batch(tpl).push(x, z, yaw, scale, pose, team, lift, flash, sourceColor);
    this.frame.drawn++;
  }

  skip(): void {
    this.frame.skipped++;
  }

  end(): void {
    for (const b of this.batches.values()) b.end();
  }

  /** What a batch holds after the last frame (tests): instances, their positions, frame rows and light colours. */
  instances(name: string): { count: number; pose: number[]; anim: number[]; team: number[] } {
    const b = this.batches.get(name);
    if (!b) return { count: 0, pose: [], anim: [], team: [] };
    return b.snapshot();
  }

  /** Draw calls this layer issued last frame (body and outline per model in view). */
  get draws(): number {
    let n = 0;
    for (const b of this.batches.values()) if (b.count > 0) n += b.outlineOn ? 2 : 1;
    return n;
  }

  dispose(): void {
    for (const b of this.batches.values()) b.dispose(this.scene);
    this.batches.clear();
  }
}
