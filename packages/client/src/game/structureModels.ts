// Node, Gate and Core as their models (art/models/structures), with the integration rules that came out of the
// models' proof scene: the toon shader with the three-channel light mask
// (team light, core light, sequenced light with `level`), its max-filtered mips, double-sided materials, the ink
// hull; `aim` (yaw) and `pitch` (below the horizon, at most `pitchMax`) set every frame and keyed by no clip; clips
// by layer played together with weight 1, `destroyed` alone; shots from the `muzzle*` bones; +Z towards the camera.
// The state comes from structureDirector.ts. Each structure is its own skinned instance (a map has eight or ten).
import * as THREE from "three";
import type { GLTF } from "three/examples/jsm/loaders/GLTFLoader.js";
import { MeshoptSimplifier } from "three/examples/jsm/libs/meshopt_simplifier.module.js";
import { clone as cloneSkinned } from "three/examples/jsm/utils/SkeletonUtils.js";
import type { StructurePose, StructureSpec } from "./structureDirector.ts";
import { damagedThreshold } from "./structureDirector.ts";
import { enableActorLayer, unregisterActorMesh } from "./render/actorRim.ts";
import { createStructMaterial, createStructOutlineMaterial, structLedTexture } from "./worldShaders.ts";
import { smoothedNormals } from "./toon.ts";

export interface StructureEntry {
  label: string;
  kind: "node" | "gate" | "core";
  glb: string;
  height: number;
  radius: number;
  dims: [number, number, number];
  range: number;
  aimBone: string;
  pitchBone: string;
  pitchMax: number;
  muzzles: string[];
  sockets: Record<string, [number, number, number]>;
  hitPoint: [number, number, number];
  clips: StructureSpec["clips"];
  states: Record<string, { enter?: string }>;
}

export interface StructureTemplate {
  name: string;
  entry: StructureEntry;
  scene: THREE.Group;
  clips: THREE.AnimationClip[];
  base: Map<THREE.Mesh, THREE.Texture>;
  led: Map<THREE.Mesh, THREE.Texture>;
  /** A version of each mesh with STRUCTURE_LOD_SHARE of its triangles over the same vertices (software renderer). */
  far: Map<THREE.Mesh, THREE.BufferGeometry>;
  triangles: number;
}

/** Share of the triangles a structure keeps on a software renderer (where every triangle costs the CPU). */
export const STRUCTURE_LOD_SHARE = 0.4;

/** The game's structure kinds to the models: outer and middle Nodes are Nodes. */
export const STRUCTURE_MODEL: Record<string, "node" | "gate" | "core"> = { outer: "node", middle: "node", gate: "gate", core: "core" };

export function specOf(entry: StructureEntry): StructureSpec {
  return { kind: entry.kind, clips: entry.clips, damagedBelow: damagedThreshold(entry.states.damaged?.enter) };
}

export async function prepareStructureTemplate(name: string, entry: StructureEntry, gltf: GLTF): Promise<StructureTemplate> {
  const scene = gltf.scene;
  scene.updateMatrixWorld(true);
  const tpl: StructureTemplate = { name, entry, scene, clips: gltf.animations, base: new Map(), led: new Map(), far: new Map(), triangles: 0 };
  const meshes: THREE.Mesh[] = [];
  scene.traverse((o) => {
    const m = o as THREE.Mesh;
    if (!m.isMesh) return;
    const geo = m.geometry as THREE.BufferGeometry;
    geo.setAttribute("toonNormal", new THREE.BufferAttribute(smoothedNormals(geo, 1), 3));
    geo.setAttribute("outlineNormal", new THREE.BufferAttribute(smoothedNormals(geo, 2), 3));
    const mat = m.material as THREE.MeshStandardMaterial;
    const base = mat.map as THREE.Texture;
    base.colorSpace = THREE.SRGBColorSpace;
    const small = ((base.image as { width?: number } | undefined)?.width ?? 0) <= 16;
    if (small) {
      base.magFilter = THREE.NearestFilter;
      base.minFilter = THREE.NearestFilter;
      base.generateMipmaps = false;
      base.needsUpdate = true;
    } else {
      base.anisotropy = 4;
    }
    let led: THREE.Texture;
    if (mat.emissiveMap) {
      led = structLedTexture(mat.emissiveMap.image as ImageBitmap);
      led.flipY = mat.emissiveMap.flipY;
    } else {
      led = new THREE.DataTexture(new Uint8Array([0, 0, 0, 255]), 1, 1);
      led.needsUpdate = true;
    }
    tpl.base.set(m, base);
    tpl.led.set(m, led);
    tpl.triangles += (geo.index?.count ?? geo.getAttribute("position").count) / 3;
    meshes.push(m);
  });
  await MeshoptSimplifier.ready;
  for (const m of meshes) {
    const geo = m.geometry as THREE.BufferGeometry;
    const index = geo.index;
    if (!index || index.count < 900) continue;
    const src = index.array instanceof Uint32Array ? index.array : new Uint32Array(index.array as ArrayLike<number>);
    const pos = geo.getAttribute("position") as THREE.BufferAttribute;
    const positions = pos.array instanceof Float32Array && pos.itemSize === 3 ? pos.array : Float32Array.from({ length: pos.count * 3 }, (_, i) => pos.getComponent(Math.floor(i / 3), i % 3));
    const [out] = MeshoptSimplifier.simplify(src, positions, 3, Math.floor((src.length * STRUCTURE_LOD_SHARE) / 3) * 3, 0.02, ["LockBorder"]);
    const far = new THREE.BufferGeometry();
    for (const [k, a] of Object.entries(geo.attributes)) far.setAttribute(k, a);
    far.setIndex(new THREE.BufferAttribute(out, 1));
    far.boundingSphere = geo.boundingSphere;
    far.boundingBox = geo.boundingBox;
    tpl.far.set(m, far);
  }
  return tpl;
}

// Body cutaways discard armour fragments. Ground marks must still respect the solid mesh there.
const STRUCTURE_RING_STENCIL = 4;
export const groundRingDepth = {
  depthTest: true,
  depthWrite: false,
  stencilWrite: true,
  stencilWriteMask: 0,
  stencilFunc: THREE.EqualStencilFunc,
  stencilRef: 0,
  stencilFuncMask: STRUCTURE_RING_STENCIL,
};

export class StructureModel {
  readonly object = new THREE.Group();
  readonly tpl: StructureTemplate;
  private readonly model: THREE.Object3D;
  private readonly mixer: THREE.AnimationMixer;
  private readonly actions = new Map<string, THREE.AnimationAction>();
  private readonly mats: THREE.ShaderMaterial[] = [];
  private readonly outlines: THREE.Mesh[] = [];
  private readonly aimBone: THREE.Object3D | null;
  private readonly pitchBone: THREE.Object3D | null;
  private readonly liftBone: THREE.Object3D | null;
  private readonly muzzles: THREE.Object3D[];
  private readonly shadow: THREE.Mesh;
  private readonly ringMask = new THREE.MeshBasicMaterial({
    colorWrite: false, depthWrite: false, side: THREE.DoubleSide, stencilWrite: true,
    stencilRef: STRUCTURE_RING_STENCIL, stencilWriteMask: STRUCTURE_RING_STENCIL, stencilZPass: THREE.ReplaceStencilOp,
  });

  /** `lowDetail`: draw the reduced meshes (a software renderer). */
  constructor(tpl: StructureTemplate, team: THREE.Color, outlines: boolean, lowDetail = false) {
    this.tpl = tpl;
    this.model = cloneSkinned(tpl.scene);
    const src: THREE.Mesh[] = [];
    tpl.scene.traverse((o) => {
      if ((o as THREE.Mesh).isMesh) src.push(o as THREE.Mesh);
    });
    const dst: THREE.Mesh[] = [];
    this.model.traverse((o) => {
      if ((o as THREE.Mesh).isMesh) dst.push(o as THREE.Mesh);
    });
    const core = tpl.entry.kind === "core";
    dst.forEach((m, i) => {
      m.frustumCulled = false;
      const far = tpl.far.get(src[i]);
      if (lowDetail && far) m.geometry = far;
      const mat = createStructMaterial(tpl.base.get(src[i]) as THREE.Texture, tpl.led.get(src[i]) as THREE.Texture, team, core);
      m.material = mat;
      enableActorLayer(m);
      this.mats.push(mat);
      const sk = m as THREE.SkinnedMesh;
      let ol: THREE.Mesh;
      if (sk.isSkinnedMesh) {
        const o = new THREE.SkinnedMesh(m.geometry, createStructOutlineMaterial(core));
        o.bind(sk.skeleton, sk.bindMatrix);
        ol = o;
      } else {
        ol = new THREE.Mesh(m.geometry, createStructOutlineMaterial(core));
      }
      const mask = ol.clone(false);
      mask.material = this.ringMask;
      mask.frustumCulled = false;
      m.add(mask);
      ol.frustumCulled = false;
      ol.visible = outlines;
      this.outlines.push(ol);
      m.add(ol);
    });
    this.object.add(this.model);
    // A soft contact shadow under the footprint, as in the proof scene.
    this.shadow = new THREE.Mesh(
      new THREE.CircleGeometry(tpl.entry.radius * 0.96, 48).rotateX(-Math.PI / 2),
      new THREE.MeshBasicMaterial({ color: 0x000000, transparent: true, opacity: 0.32, depthWrite: false }),
    );
    this.shadow.position.y = 0.012;
    this.shadow.renderOrder = 1;
    this.object.add(this.shadow);
    this.mixer = new THREE.AnimationMixer(this.model);
    for (const clip of tpl.clips) {
      const a = this.mixer.clipAction(clip);
      a.setLoop(tpl.entry.clips[clip.name]?.loop ? THREE.LoopRepeat : THREE.LoopOnce, Infinity);
      a.clampWhenFinished = true;
      a.play();
      a.setEffectiveWeight(0);
      this.actions.set(clip.name, a);
    }
    this.aimBone = this.model.getObjectByName(tpl.entry.aimBone) ?? null;
    this.pitchBone = this.model.getObjectByName(tpl.entry.pitchBone) ?? null;
    this.liftBone = tpl.entry.kind === "gate" ? (this.model.getObjectByName("lift") ?? null) : null;
    this.muzzles = tpl.entry.muzzles.map((n) => this.model.getObjectByName(n)).filter((o): o is THREE.Object3D => o !== undefined);
  }

  /** Poses the structure: clip layers, lights, aim (yaw relative to the structure, radians) and pitch. */
  apply(pose: StructurePose, aim: number, pitch: number): void {
    for (const a of this.actions.values()) a.setEffectiveWeight(0);
    for (const l of pose.layers) {
      const a = this.actions.get(l.clip);
      if (!a) continue;
      a.setEffectiveWeight(l.weight ?? 1);
      a.time = l.time;
    }
    this.mixer.update(0);
    if (this.liftBone) {
      // Hide the intact turret head on the blast frame instead of sliding it through the broken ruin roof.
      const down = pose.state === "down" || pose.state === "recharging";
      this.liftBone.scale.setScalar(down ? 0 : 1);
    }
    if (this.aimBone) this.aimBone.rotation.set(0, aim, 0);
    if (this.pitchBone) this.pitchBone.rotation.set(pitch, 0, 0);
    for (const m of this.mats) {
      m.uniforms.level.value = pose.level;
      m.uniforms.ledPower.value = pose.ledPower;
      m.uniforms.seqPower.value = pose.seqPower;
      m.uniforms.corePower.value = pose.corePower * pose.ledPower;
    }
    this.object.updateMatrixWorld(true);
  }

  /** World position of muzzle `i` (alternating barrels), or the top of the structure. */
  muzzle(i: number, out: THREE.Vector3): THREE.Vector3 {
    if (this.muzzles.length === 0) return this.object.localToWorld(out.set(0, this.tpl.entry.height, 0));
    return this.muzzles[i % this.muzzles.length].getWorldPosition(out);
  }

  get muzzleCount(): number {
    return this.muzzles.length;
  }

  /** Angle below the horizon from the muzzle height to a point, clamped to pitchMax (as the proof scene does). */
  pitchTo(dist: number, h: number): number {
    const e = this.tpl.entry;
    const m = e.sockets[e.muzzles[0]] ?? [0, e.height, 0];
    const scale = this.object.scale.x;
    const d = dist - Math.abs(m[2]) * scale * 0.5;
    return Math.max(0, Math.min((e.pitchMax * Math.PI) / 180, Math.atan2(m[1] * scale - h, Math.max(d, 0.5))));
  }

  setOutline(on: boolean): void {
    for (const o of this.outlines) o.visible = on;
  }

  dispose(): void {
    this.mixer.stopAllAction();
    this.mixer.uncacheRoot(this.model);
    this.model.traverse((o) => {
      if ((o as THREE.Mesh).isMesh) unregisterActorMesh(o as THREE.Mesh);
    });
    for (const m of this.mats) m.dispose();
    for (const o of this.outlines) (o.material as THREE.Material).dispose();
    this.ringMask.dispose();
    this.shadow.geometry.dispose();
    (this.shadow.material as THREE.Material).dispose();
  }
}
