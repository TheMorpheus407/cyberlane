import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { clone } from "three/examples/jsm/utils/SkeletonUtils.js";
import { shareSkeletons } from "../src/game/sharedSkeletons.ts";

// A model as GLTFLoader builds one: two parts on one skin, a third on a skin of its own.
function model(): THREE.Group {
  const root = new THREE.Group();
  const hips = new THREE.Bone();
  const spine = new THREE.Bone();
  spine.position.set(0, 0.5, 0);
  hips.add(spine);
  root.add(hips);
  const geometry = new THREE.BufferGeometry();
  geometry.setAttribute("position", new THREE.Float32BufferAttribute([0, 0, 0, 0, 1, 0, 1, 0, 0], 3));
  geometry.setAttribute("skinIndex", new THREE.Uint16BufferAttribute([0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0], 4));
  geometry.setAttribute("skinWeight", new THREE.Float32BufferAttribute([1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0], 4));
  root.updateMatrixWorld(true);
  const skin = new THREE.Skeleton([hips, spine]);
  const own = new THREE.Skeleton([hips, spine]);
  for (const s of [skin, skin, own]) {
    const part = new THREE.SkinnedMesh(geometry, new THREE.MeshBasicMaterial());
    root.add(part);
    part.bind(s, new THREE.Matrix4().makeTranslation(0, 0.1, 0));
  }
  return root;
}

const meshes = (o: THREE.Object3D): THREE.SkinnedMesh[] => o.children.filter((c): c is THREE.SkinnedMesh => (c as THREE.SkinnedMesh).isSkinnedMesh);

describe("shared skeletons of a figure copy", () => {
  it("binds parts that shared a skeleton in the model to one skeleton of the copy and leaves the rest", () => {
    const original = model();
    const copy = clone(original);
    const parts = meshes(copy);
    assert.notEqual(parts[0].skeleton, parts[1].skeleton, "the copy starts with a skeleton per part");
    shareSkeletons(meshes(original), parts);
    assert.equal(parts[0].skeleton, parts[1].skeleton);
    assert.notEqual(parts[2].skeleton, parts[0].skeleton);
    assert.ok(parts[0].skeleton.bones.every((b) => copy.getObjectById(b.id) === b), "the shared skeleton moves the copy's bones");
  });

  it("gives every part the same bone matrices and bind matrices as before", () => {
    const original = model();
    const copy = clone(original);
    const parts = meshes(copy);
    const own = parts.map((p) => p.skeleton);
    const bind = parts.map((p) => [p.bindMatrix.clone(), p.bindMatrixInverse.clone()]);
    shareSkeletons(meshes(original), parts);
    parts.forEach((p, i) => assert.ok(p.bindMatrix.equals(bind[i][0]) && p.bindMatrixInverse.equals(bind[i][1])));
    const spine = parts[0].skeleton.bones[1];
    spine.rotation.set(0.4, -0.2, 0.9);
    copy.position.set(3, 0, -2);
    copy.updateMatrixWorld(true);
    parts.forEach((p, i) => {
      own[i].update();
      p.skeleton.update();
      assert.deepEqual(Array.from(p.skeleton.boneMatrices ?? []), Array.from(own[i].boneMatrices ?? []));
    });
  });
});
