import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { collapseUniformMaterials, isAttachedToScene, isVisibleInScene } from "../src/game/render/passVisibility.ts";

describe("passVisibility", () => {
  it("detects effective visibility and scene attachment across parent chains", () => {
    const scene = new THREE.Scene();
    const group = new THREE.Group();
    const mesh = new THREE.Mesh();
    group.add(mesh);
    scene.add(group);

    assert.equal(isVisibleInScene(mesh, scene), true);
    assert.equal(isAttachedToScene(mesh, scene), true);

    group.visible = false;
    assert.equal(isVisibleInScene(mesh, scene), false);
    assert.equal(isAttachedToScene(mesh, scene), true);

    group.visible = true;
    scene.remove(group);
    assert.equal(isVisibleInScene(mesh, scene), false);
    assert.equal(isAttachedToScene(mesh, scene), false);
  });

  it("collapses identical material arrays to a single material while preserving mixed arrays", () => {
    const a = new THREE.MeshBasicMaterial();
    const b = new THREE.MeshBasicMaterial();
    assert.equal(collapseUniformMaterials([a, a, a]), a);
    const mixed = collapseUniformMaterials([a, b, a]);
    assert.ok(Array.isArray(mixed));
    assert.deepEqual(mixed, [a, b, a]);
    a.dispose();
    b.dispose();
  });
});
