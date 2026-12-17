import * as THREE from "three";
import { loadGlb } from "../../glb.ts";
import type { WorldQuality } from "../../render/quality.ts";
import { spatialCells } from "../spatialCells.ts";
import { OPTICS_LAYER } from "../../render/streetOptics.ts";
import { foundationSites, quaySites, type BankSite } from "./bankPlan.ts";
import type { StreetVolume } from "../shopPlan.ts";
import type { Overlook } from "../overlook.ts";
import { PackedCellBatch, type InstanceCell } from "../packedInstances.ts";

const quay = new URL("../../../../../../art/world/gen/edges/quay.glb", import.meta.url).href;
const podium = new URL("../../../../../../art/world/gen/edges/foundation.glb", import.meta.url).href;

export function bankFoundations(places: readonly (StreetVolume & { bottom: number })[], width: number, height: number,
  quality: WorldQuality = "high", overlook: Overlook | null = null, open: (x: number, y: number) => boolean = () => false) {
  const mesh = new THREE.Group();
  mesh.matrixAutoUpdate = false;
  mesh.matrixWorldAutoUpdate = false;
  const batches: PackedCellBatch[] = [];
  const materials = new Set<THREE.Material>(), textures = new Set<THREE.Texture>();
  const geometries = new Set<THREE.BufferGeometry>();
  const frustum = new THREE.Frustum();
  const proj = new THREE.Matrix4();
  const lastProj = new THREE.Matrix4();
  let hasFrustum = false;
  let dirty = true;
  let closed = false;
  async function insert(url: string, sites: BankSite[]): Promise<void> {
    if (!sites.length) return;
    const { scene } = await loadGlb(url, "retaining module");
    scene.updateMatrixWorld(true);
    const box = new THREE.Box3().setFromObject(scene, true);
    const size = box.getSize(new THREE.Vector3()), pivot = box.getCenter(new THREE.Vector3());
    pivot.y = box.min.y;
    const transform = new THREE.Object3D();
    const cells = spatialCells(sites, 28);
    scene.traverse(object => {
      if (!(object instanceof THREE.Mesh)) return;
      const source = object.geometry as THREE.BufferGeometry;
      const geometry = source.applyMatrix4(object.matrixWorld).translate(-pivot.x, -pivot.y, -pivot.z);
      geometries.add(geometry);
      const surface: THREE.Material | THREE.Material[] = object.material;
      for (const material of Array.isArray(surface) ? surface : [surface]) {
        materials.add(material);
        for (const value of Object.values(material)) if (value instanceof THREE.Texture) textures.add(value);
        if (material instanceof THREE.MeshStandardMaterial) {
          if (quality !== "high") material.normalMap = null;
          if (quality === "low") {
            material.roughnessMap = null;
            material.metalnessMap = null;
            material.aoMap = null;
          }
        }
      }
      if (closed) return;
      const packedCells: InstanceCell[] = [];
      for (const cell of cells) {
        const matrices = new Float32Array(cell.length * 16);
        let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity, minZ = Infinity, maxZ = -Infinity;
        cell.forEach((site, i) => {
          transform.position.set(site.x, site.bottom, site.y);
          transform.rotation.y = site.yaw;
          transform.scale.set(site.width / size.x, site.height / size.y, site.depth / size.z);
          transform.updateMatrix();
          matrices.set(transform.matrix.elements, i * 16);
          const half = Math.max(site.width, site.depth) * 0.6;
          if (site.x - half < minX) minX = site.x - half;
          if (site.x + half > maxX) maxX = site.x + half;
          if (site.bottom < minY) minY = site.bottom;
          if (site.bottom + site.height > maxY) maxY = site.bottom + site.height;
          if (site.y - half < minZ) minZ = site.y - half;
          if (site.y + half > maxZ) maxZ = site.y + half;
        });
        const cx = (minX + maxX) * 0.5;
        const cy = (minY + maxY) * 0.5;
        const cz = (minZ + maxZ) * 0.5;
        const r = Math.hypot(maxX - minX, maxY - minY, maxZ - minZ) * 0.5 + 8;
        packedCells.push({ sphere: new THREE.Sphere(new THREE.Vector3(cx, cy, cz), r), matrices, count: cell.length });
      }
      const batch = new PackedCellBatch(geometry, surface, packedCells);
      batch.mesh.layers.enable(OPTICS_LAYER);
      if (hasFrustum) batch.update(frustum);
      else batch.packAll();
      batches.push(batch);
      mesh.add(batch.mesh);
      dirty = true;
    });
    if (closed) release();
  }
  function release(): void {
    for (const geometry of geometries) geometry.dispose();
    for (const texture of textures) texture.dispose();
    for (const material of materials) material.dispose();
    geometries.clear(); textures.clear(); materials.clear();
  }
  void insert(quay, quaySites(width, height, overlook)).catch(() => {});
  void insert(podium, foundationSites(places, width, height, open)).catch(() => {});
  return {
    mesh,
    update(eye?: THREE.Camera) {
      if (!eye || !batches.length) return;
      proj.multiplyMatrices(eye.projectionMatrix, eye.matrixWorldInverse);
      if (!dirty && hasFrustum && proj.equals(lastProj)) return;
      lastProj.copy(proj);
      frustum.setFromProjectionMatrix(proj);
      hasFrustum = true;
      dirty = false;
      for (const batch of batches) batch.update(frustum);
    },
    dispose() {
      closed = true;
      for (const batch of batches) batch.dispose();
      release();
    },
  };
}
