import * as THREE from "three";
import type { GLTF } from "three/examples/jsm/loaders/GLTFLoader.js";
import type { KitDims } from "./placements.ts";
import { maxMipLedTexture, smoothedNormals } from "../toon.ts";
import { castingKit, glowKit } from "./kitDelivery.ts";

export interface KitEntry extends KitDims {
  glb: string;
  group: string;
  outline: boolean;
  smooth?: number;
  glow?: boolean;
  clips?: Record<string, { duration: number; loop: boolean }>;
  hover?: number;
}

export interface KitMesh {
  geometry: THREE.BufferGeometry;
  base: THREE.Texture;
  led: THREE.Texture | null;
  emissive?: THREE.Texture | null;
  finish?: { normal: THREE.Texture; orm: THREE.Texture };
  /** The normal map of a part that is no casting: surface detail a reduced mesh no longer has. */
  relief?: THREE.Texture;
  /** The same mesh reduced, with the same UVs (see attachReduced): for the picture beyond the near field. */
  far?: THREE.BufferGeometry;
  /** Reduced further, for the shadow pass and the road's mirror. */
  passes?: THREE.BufferGeometry;
}

export interface KitTemplate {
  name: string;
  entry: KitEntry;
  meshes: KitMesh[];
  /** The part as loaded (animated pickups are cloned from it). */
  gltf: GLTF;
}

/** The nearest relative of a part that could not be loaded. */
const STAND_IN: Record<string, string> = {
  wall_4m: "wall_2m",
  frontage_rail_4m: "wall_4m",
  service_fence_2m: "wall_2m",
  ground_alley_4m: "ground_lane_4m",
  ground_trench_4m: "ground_lane_4m",
  ground_base_4m: "ground_lane_4m",
  ground_lane_4m: "ground_alley_4m",
};

const DENSE_VERTICES = 40000;

function smallTexture(tex: THREE.Texture): boolean {
  return ((tex.image as { width?: number } | undefined)?.width ?? 0) <= 128;
}

/** Normals, textures and the part's node transforms baked into its geometry (instances share it). */
export function prepareKitTemplate(name: string, entry: KitEntry, gltf: GLTF): KitTemplate {
  gltf.scene.updateMatrixWorld(true);
  const meshes: KitMesh[] = [];
  gltf.scene.traverse((o) => {
    const m = o as THREE.Mesh;
    if (!m.isMesh || (m as THREE.SkinnedMesh).isSkinnedMesh) return;
    const mat = m.material as THREE.MeshStandardMaterial;
    const src = m.geometry as THREE.BufferGeometry;
    // Animated parts keep their own scene; the instanced copy bakes the rest pose.
    const geo = src.clone();
    geo.applyMatrix4(m.matrixWorld);
    const smooth = entry.smooth;
    // A mesh as the generator delivered it has a vertex every few millimetres: its own normals are already the
    // smooth surface, and welding a third of a million vertices four times would hold the page for seconds.
    const dense = src.getAttribute("position").count > DENSE_VERTICES;
    const own = (g: THREE.BufferGeometry): Float32Array => (g.getAttribute("normal").array as Float32Array).slice();
    const toonN = smooth && !dense ? smoothedNormals(geo, smooth) : own(geo);
    geo.setAttribute("toonNormal", new THREE.BufferAttribute(toonN, 3));
    geo.setAttribute("outlineNormal", new THREE.BufferAttribute(dense ? own(geo) : smoothedNormals(geo, entry.smooth ? 2 : 0), 3));
    src.setAttribute("toonNormal", new THREE.BufferAttribute(dense ? own(src) : smoothedNormals(src, smooth ?? 0), 3));
    src.setAttribute("outlineNormal", new THREE.BufferAttribute(dense ? own(src) : smoothedNormals(src, entry.smooth ? 2 : 0), 3));
    const base = mat.map as THREE.Texture;
    base.colorSpace = THREE.SRGBColorSpace;
    if (smallTexture(base)) {
      base.magFilter = THREE.NearestFilter;
      base.minFilter = THREE.NearestFilter;
      base.generateMipmaps = false;
    }
    base.needsUpdate = true;
    let led: THREE.Texture | null = null;
    let emissive: THREE.Texture | null = null;
    const isSelfLit = glowKit.has(name);
    if (mat.emissiveMap) {
      const e = mat.emissiveMap;
      if (isSelfLit) {
        emissive = e;
        emissive.colorSpace = THREE.SRGBColorSpace;
        emissive.needsUpdate = true;
      } else if (smallTexture(e)) {
        led = e;
        led.colorSpace = THREE.NoColorSpace;
        led.magFilter = THREE.NearestFilter;
        led.minFilter = THREE.NearestFilter;
        led.generateMipmaps = false;
        led.needsUpdate = true;
      } else {
        led = maxMipLedTexture(e.image as ImageBitmap);
        led.flipY = e.flipY;
      }
    }
    const casting = castingKit.has(name) && mat.normalMap && mat.roughnessMap;
    const finish = casting ? { normal: mat.normalMap!, orm: mat.roughnessMap! } : undefined;
    meshes.push({ geometry: geo, base, led, emissive, finish, relief: casting ? undefined : mat.normalMap ?? undefined });
  });
  return { name, entry, meshes, gltf };
}

export type DrawablePart = Pick<KitTemplate, "name" | "entry" | "meshes">;

export interface KitLibrary<T extends DrawablePart = KitTemplate> {
  templates: Map<string, T>;
  /** Parts asked for that could not be loaded. */
  missing: string[];
  /** The kit table (sizes, groups, outline flags). */
  table: Record<string, KitEntry>;
}

/** The stand-in for a part (itself if it is there), or null. */
export function kitPart<T extends DrawablePart>(lib: KitLibrary<T>, part: string): T | null {
  const seen = new Set<string>();
  let p: string | undefined = part;
  while (p && !seen.has(p)) {
    const t = lib.templates.get(p);
    if (t) return t;
    seen.add(p);
    p = STAND_IN[p];
  }
  return null;
}

/**
 * A reduced mesh of a part whose template is the generator's full delivery. It has the delivery's own UVs, so it
 * wears the template's maps and material; it is drawn in place of the full mesh where the difference cannot be seen
 * (`far`: beyond the camera's near field; `passes`: in the shadow pass and the road's mirror). The reduced file's
 * own maps are freed.
 */
export function attachReduced(template: KitTemplate, role: "far" | "passes", gltf: GLTF): void {
  gltf.scene.updateMatrixWorld(true);
  let index = 0;
  gltf.scene.traverse((o) => {
    const m = o as THREE.Mesh;
    if (!m.isMesh || (m as THREE.SkinnedMesh).isSkinnedMesh) return;
    const mesh = template.meshes[index++];
    if (!mesh) return;
    const geo = (m.geometry as THREE.BufferGeometry).clone();
    geo.applyMatrix4(m.matrixWorld);
    const normals = geo.getAttribute("normal").array as Float32Array;
    geo.setAttribute("toonNormal", new THREE.BufferAttribute(normals.slice(), 3));
    geo.setAttribute("outlineNormal", new THREE.BufferAttribute(normals.slice(), 3));
    mesh[role] = geo;
    for (const value of Object.values(m.material as THREE.MeshStandardMaterial)) {
      if (value instanceof THREE.Texture) value.dispose();
    }
  });
}
