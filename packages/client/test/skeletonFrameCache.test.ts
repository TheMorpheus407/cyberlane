import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { beginSkeletonFrame, endSkeletonFrame, invalidateSkeleton, isSkeletonFrameActive } from "../src/game/render/skeletonFrameCache.ts";

function makeSkeleton(): { root: THREE.Bone; child: THREE.Bone; skeleton: THREE.Skeleton } {
  const root = new THREE.Bone();
  const child = new THREE.Bone();
  child.position.set(0, 1, 0);
  root.add(child);
  root.updateMatrixWorld(true);
  const skeleton = new THREE.Skeleton([root, child]);
  skeleton.computeBoneTexture();
  return { root, child, skeleton };
}

describe("skeletonFrameCache", () => {
  it("computes bone matrices and bumps boneTexture version once per render frame across passes", () => {
    const { root, child, skeleton } = makeSkeleton();
    const tex = skeleton.boneTexture!;
    const v0 = tex.version;

    child.position.set(1, 2, 3);
    root.updateMatrixWorld(true);

    beginSkeletonFrame();
    assert.equal(isSkeletonFrameActive(), true);
    try {
      // Simulate 5 render passes touching the same skeleton without moving bones.
      skeleton.update();
      assert.ok(skeleton.boneMatrices);
      const afterFirst = new Float32Array(skeleton.boneMatrices);
      const v1 = tex.version;
      assert.equal(v1, v0 + 1);

      for (let pass = 1; pass < 5; pass++) skeleton.update();
      assert.equal(tex.version, v1, "subsequent passes in the same frame must not dirty boneTexture");
      assert.deepEqual(skeleton.boneMatrices, afterFirst);
    } finally {
      endSkeletonFrame();
    }
    assert.equal(isSkeletonFrameActive(), false);

    // Next frame: moving a bone and updating must recompute identically to uncached Skeleton.update.
    child.position.set(-2, 0.5, 4);
    root.updateMatrixWorld(true);
    const vBeforeFrame2 = tex.version;
    beginSkeletonFrame();
    try {
      skeleton.update();
      assert.equal(tex.version, vBeforeFrame2 + 1);
    } finally {
      endSkeletonFrame();
    }
    assert.ok(skeleton.boneMatrices);
    const cachedMatrices = new Float32Array(skeleton.boneMatrices);

    // Compare bit-for-bit against direct uncached update outside the frame lock.
    skeleton.update();
    assert.deepEqual(cachedMatrices, skeleton.boneMatrices);
  });

  it("supports nested calls and explicit invalidation", () => {
    const { skeleton } = makeSkeleton();
    const tex = skeleton.boneTexture!;
    const v0 = tex.version;

    beginSkeletonFrame();
    beginSkeletonFrame();
    try {
      skeleton.update();
      assert.equal(tex.version, v0 + 1);
      invalidateSkeleton(skeleton);
      skeleton.update();
      assert.equal(tex.version, v0 + 2);
    } finally {
      endSkeletonFrame();
      assert.equal(isSkeletonFrameActive(), true);
      endSkeletonFrame();
    }
    assert.equal(isSkeletonFrameActive(), false);
  });
});
