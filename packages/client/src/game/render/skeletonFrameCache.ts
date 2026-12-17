// Deduplicates THREE.Skeleton.update() across the multiple render passes of a single match frame.
// Between scene.updateMatrixWorld() and the end of bars.render(), no bone moves; updating each
// skeleton once avoids redundant bone matrix multiplications and boneTexture texSubImage2D uploads.
import * as THREE from "three";

const originalUpdate = THREE.Skeleton.prototype.update;
const updatedEpoch = new WeakMap<THREE.Skeleton, number>();
let frameEpoch = 0;
let activeDepth = 0;

function cachedUpdate(this: THREE.Skeleton): void {
  if (updatedEpoch.get(this) === frameEpoch) return;
  updatedEpoch.set(this, frameEpoch);
  originalUpdate.call(this);
}

/**
 * Begins a render-pass frame in which each Skeleton computes its bone matrices and marks its
 * boneTexture dirty at most once. Must be paired with `endSkeletonFrame()` (in a `finally` block).
 */
export function beginSkeletonFrame(): void {
  if (activeDepth === 0) {
    frameEpoch++;
    THREE.Skeleton.prototype.update = cachedUpdate;
  }
  activeDepth++;
}

/** Ends the render-pass frame and restores THREE.Skeleton.prototype.update immediately. */
export function endSkeletonFrame(): void {
  if (activeDepth <= 0) return;
  activeDepth--;
  if (activeDepth === 0) {
    THREE.Skeleton.prototype.update = originalUpdate;
  }
}

/** Forces a skeleton to recompute on its next update even inside an active frame (e.g. mid-frame re-pose). */
export function invalidateSkeleton(skeleton: THREE.Skeleton): void {
  updatedEpoch.delete(skeleton);
}

/** True while a render-pass frame lock is active (diagnostics and tests). */
export function isSkeletonFrameActive(): boolean {
  return activeDepth > 0;
}
