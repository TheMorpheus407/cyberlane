import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { updateShownMatrices } from "../src/game/shownMatrices.ts";

// A scene as the match has one: a moving unit with a skinned body and a camera on it, a static block whose world
// matrix was set once, and a hidden pool of effects.
function scene(): { root: THREE.Scene; unit: THREE.Group; body: THREE.SkinnedMesh; pool: THREE.Group; spark: THREE.Mesh } {
  const root = new THREE.Scene();
  root.matrixAutoUpdate = false;
  root.matrixWorldAutoUpdate = false;
  const unit = new THREE.Group();
  unit.position.set(4, 0, -2);
  unit.rotation.y = 0.7;
  const bone = new THREE.Bone();
  bone.position.set(0, 1, 0);
  unit.add(bone);
  const body = new THREE.SkinnedMesh(new THREE.BufferGeometry(), new THREE.MeshBasicMaterial());
  body.position.set(0, 0.2, 0);
  unit.add(body);
  body.bind(new THREE.Skeleton([bone]), new THREE.Matrix4());
  unit.add(new THREE.PerspectiveCamera());
  const block = new THREE.Mesh();
  block.position.set(10, 0, 3);
  block.updateMatrixWorld(true);
  block.matrixAutoUpdate = false;
  block.matrixWorldAutoUpdate = false;
  const pool = new THREE.Group();
  pool.visible = false;
  const spark = new THREE.Mesh();
  spark.position.set(1, 2, 3);
  pool.add(spark);
  root.add(unit, block, pool);
  return { root, unit, body, pool, spark };
}

const worlds = (root: THREE.Object3D): number[][] => {
  const out: number[][] = [];
  root.traverse((o) => {
    out.push([...o.matrixWorld.elements]);
    if ((o as THREE.SkinnedMesh).isSkinnedMesh) out.push([...(o as THREE.SkinnedMesh).bindMatrixInverse.elements]);
    if ((o as THREE.Camera).isCamera) out.push([...(o as THREE.Camera).matrixWorldInverse.elements]);
  });
  return out;
};

describe("matrices of shown objects", () => {
  it("gives everything shown the matrices three's full walk gives, and leaves the hidden pool alone", () => {
    const shown = scene();
    const full = scene();
    for (const s of [shown, full]) {
      s.unit.position.x += 1.5;
      s.unit.rotation.y += 0.3;
      s.body.position.y = 0.4;
    }
    updateShownMatrices(shown.root);
    full.root.updateMatrixWorld();
    shown.pool.visible = true;
    full.pool.visible = true;
    const pick = (s: ReturnType<typeof scene>): number[][] => worlds(s.unit).concat(worlds(s.root.children[1]));
    assert.deepEqual(pick(shown), pick(full));
    assert.ok(shown.spark.matrixWorld.equals(new THREE.Matrix4()), "a hidden object is not walked");
  });

  it("brings a hidden object up to date in the frame that shows it", () => {
    const shown = scene();
    const full = scene();
    updateShownMatrices(shown.root);
    full.root.updateMatrixWorld();
    for (const s of [shown, full]) {
      s.pool.position.set(-3, 0, 5);
      s.pool.visible = true;
    }
    updateShownMatrices(shown.root);
    full.root.updateMatrixWorld();
    assert.deepEqual(worlds(shown.root), worlds(full.root));
  });
});
