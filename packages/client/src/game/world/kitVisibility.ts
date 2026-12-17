import * as THREE from "three";

/**
 * The reduced meshes of a batch whose own mesh is the generator's full delivery (same instances, same material):
 * `far` draws in the picture beyond the near field (pieces that repeat along a street only), `passes` draws in the
 * shadow pass and in the road's mirror, never in the picture.
 */
export interface ReducedBatch {
  far?: THREE.InstancedMesh;
  passes?: THREE.InstancedMesh;
}

interface Batch {
  bounds: THREE.Box3;
  centre: THREE.Vector3;
  surface: THREE.Mesh;
  reduced: ReducedBatch;
}

/**
 * Which mesh of a batch the picture draws: the full mesh for a unique prop whenever it is in view, for a repeating
 * piece (one with a `far` mesh) only within `near` metres of the camera, the far mesh beyond.
 */
export function pictureMesh(inView: boolean, hasFar: boolean, metres: number, near: number): "full" | "far" | "none" {
  if (!inView) return "none";
  return hasFar && metres >= near ? "far" : "full";
}

// A long rail or a flat floor chunk has a much larger bounding sphere than its footprint.
export class KitVisibility {
  private readonly batches: Batch[] = [];
  private readonly projection = new THREE.Matrix4();
  private readonly last = new THREE.Matrix4();
  private readonly frustum = new THREE.Frustum();
  private readonly near: number;
  private dirty = true;

  /** `near`: how far from the camera a repeating piece is still drawn at its full mesh. */
  constructor(near: number) {
    this.near = near;
  }

  add(surface: THREE.InstancedMesh, reduced: ReducedBatch = {}): void {
    surface.computeBoundingBox();
    const bounds = surface.boundingBox!.clone().expandByScalar(0.25);
    this.batches.push({ bounds, centre: bounds.getCenter(new THREE.Vector3()), surface, reduced });
    this.dirty = true;
  }

  addMesh(mesh: THREE.Mesh): void {
    if (!mesh.geometry.boundingBox) mesh.geometry.computeBoundingBox();
    const bounds = mesh.geometry.boundingBox!.clone().expandByScalar(0.25);
    this.batches.push({ bounds, centre: bounds.getCenter(new THREE.Vector3()), surface: mesh, reduced: {} });
    this.dirty = true;
  }

  update(eye?: THREE.Camera): void {
    if (!eye) return;
    this.projection.multiplyMatrices(eye.projectionMatrix, eye.matrixWorldInverse);
    if (!this.dirty && this.projection.equals(this.last)) return;
    this.last.copy(this.projection);
    this.dirty = false;
    this.frustum.setFromProjectionMatrix(this.projection);
    for (const { bounds, centre, surface, reduced } of this.batches) {
      const inView = this.frustum.intersectsBox(bounds);
      const drawn = pictureMesh(inView, reduced.far !== undefined, centre.distanceTo(eye.position), this.near);
      surface.visible = drawn === "full";
      if (reduced.far) reduced.far.visible = drawn === "far";
      if (reduced.passes) reduced.passes.visible = inView;
    }
  }
}
