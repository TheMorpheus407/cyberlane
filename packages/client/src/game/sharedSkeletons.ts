// SkeletonUtils.clone gives every skinned mesh of a copy a skeleton of its own, also where the model's meshes share
// one. three computes a skeleton's bone matrices and uploads its bone texture once for every render call that draws
// it, so a figure in seven parts did that seven times in each of the frame's passes. Binding the copies back to one
// skeleton per shared original keeps the bones, their inverses and every mesh's bind matrix as they were.
import type * as THREE from "three";

const sameBones = (a: THREE.Skeleton, b: THREE.Skeleton): boolean =>
  a.bones.length === b.bones.length
  && a.bones.every((bone, i) => bone === b.bones[i])
  && a.boneInverses.every((m, i) => m.equals(b.boneInverses[i]));

/** `copies[i]` is the clone of `originals[i]`; meshes whose originals shared a skeleton share one again. */
export function shareSkeletons(originals: readonly THREE.Object3D[], copies: readonly THREE.Object3D[]): void {
  const shared = new Map<THREE.Skeleton, THREE.Skeleton>();
  copies.forEach((copy, i) => {
    const mesh = copy as THREE.SkinnedMesh;
    const original = (originals[i] as THREE.SkinnedMesh).skeleton;
    if (!mesh.isSkinnedMesh || !original) return;
    const first = shared.get(original);
    if (!first) shared.set(original, mesh.skeleton);
    else if (sameBones(first, mesh.skeleton)) mesh.bind(first, mesh.bindMatrix);
  });
}
