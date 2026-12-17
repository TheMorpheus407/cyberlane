// Packs static frustum-culled world cells (foliage beds, quay/foundation banks) into one
// InstancedMesh per material so off-screen cells are skipped without issuing one draw call per cell.
import * as THREE from "three";

export interface InstanceCell {
  sphere: THREE.Sphere;
  /** Contiguous 16-float column-major 4x4 matrices for the instances in this cell. */
  matrices: Float32Array;
  count: number;
}

export class PackedCellBatch {
  readonly mesh: THREE.InstancedMesh;
  private readonly cells: readonly InstanceCell[];
  private readonly visibleBits: Uint8Array;
  private hasPacked = false;

  constructor(
    geometry: THREE.BufferGeometry,
    material: THREE.Material | THREE.Material[],
    cells: readonly InstanceCell[],
    layersMask?: number,
  ) {
    let capacity = 0;
    for (const c of cells) capacity += c.count;
    const mesh = new THREE.InstancedMesh(geometry, material, Math.max(1, capacity));
    mesh.count = 0;
    mesh.visible = false;
    mesh.frustumCulled = false;
    mesh.matrixAutoUpdate = false;
    mesh.matrixWorldAutoUpdate = false;
    mesh.updateMatrix();
    mesh.instanceMatrix.setUsage(THREE.DynamicDrawUsage);
    if (layersMask !== undefined) mesh.layers.mask = layersMask;
    this.mesh = mesh;
    this.cells = cells;
    this.visibleBits = new Uint8Array(cells.length);
  }

  /** Re-packs visible cells into the GPU buffer only when the visible cell set changes. */
  update(frustum: THREE.Frustum): boolean {
    const cells = this.cells;
    const bits = this.visibleBits;
    let changed = !this.hasPacked;
    for (let i = 0; i < cells.length; i++) {
      const vis = frustum.intersectsSphere(cells[i].sphere) ? 1 : 0;
      if (bits[i] !== vis) {
        bits[i] = vis;
        changed = true;
      }
    }
    if (!changed) return false;
    this.hasPacked = true;

    const dst = this.mesh.instanceMatrix.array as Float32Array;
    let total = 0;
    for (let i = 0; i < cells.length; i++) {
      if (!bits[i]) continue;
      const cell = cells[i];
      dst.set(cell.matrices, total * 16);
      total += cell.count;
    }
    this.mesh.count = total;
    this.mesh.visible = total > 0;
    if (total > 0) {
      this.mesh.instanceMatrix.clearUpdateRanges();
      this.mesh.instanceMatrix.addUpdateRange(0, total * 16);
      this.mesh.instanceMatrix.needsUpdate = true;
    }
    return true;
  }

  /** Packs all cells unconditionally (used before a camera frustum is available). */
  packAll(): void {
    const dst = this.mesh.instanceMatrix.array as Float32Array;
    let total = 0;
    for (let i = 0; i < this.cells.length; i++) {
      this.visibleBits[i] = 1;
      dst.set(this.cells[i].matrices, total * 16);
      total += this.cells[i].count;
    }
    this.hasPacked = true;
    this.mesh.count = total;
    this.mesh.visible = total > 0;
    if (total > 0) {
      this.mesh.instanceMatrix.clearUpdateRanges();
      this.mesh.instanceMatrix.addUpdateRange(0, total * 16);
      this.mesh.instanceMatrix.needsUpdate = true;
    }
  }

  dispose(): void {
    this.mesh.dispose();
  }
}
