import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { PackedCellBatch, type InstanceCell } from "../src/game/world/packedInstances.ts";
import { mergeOutlinePieces } from "../src/game/world/kitOutlines.ts";

describe("PackedCellBatch", () => {
  it("packs only frustum-visible cells and skips re-uploads when visibility is unchanged", () => {
    const geo = new THREE.BoxGeometry(1, 1, 1);
    const mat = new THREE.MeshBasicMaterial();
    const mA = new THREE.Matrix4().makeTranslation(0, 0, 0);
    const mB = new THREE.Matrix4().makeTranslation(150, 0, 150);
    const cells: InstanceCell[] = [
      { sphere: new THREE.Sphere(new THREE.Vector3(0, 0, 0), 4), matrices: new Float32Array(mA.elements), count: 1 },
      { sphere: new THREE.Sphere(new THREE.Vector3(150, 0, 150), 4), matrices: new Float32Array(mB.elements), count: 1 },
    ];
    const batch = new PackedCellBatch(geo, mat, cells);
    const cam = new THREE.PerspectiveCamera(40, 16 / 9, 0.1, 100);
    cam.position.set(0, 20, 20);
    cam.lookAt(0, 0, 0);
    cam.updateMatrixWorld();
    const frustum = new THREE.Frustum().setFromProjectionMatrix(
      new THREE.Matrix4().multiplyMatrices(cam.projectionMatrix, cam.matrixWorldInverse),
    );

    assert.equal(batch.update(frustum), true);
    assert.equal(batch.mesh.visible, true);
    assert.equal(batch.mesh.count, 1);
    const v0 = batch.mesh.instanceMatrix.version;
    assert.equal(batch.update(frustum), false);
    assert.equal(batch.mesh.instanceMatrix.version, v0);

    // Move camera away so neither cell is visible.
    cam.position.set(-150, 20, -150);
    cam.lookAt(-150, 0, -170);
    cam.updateMatrixWorld();
    frustum.setFromProjectionMatrix(new THREE.Matrix4().multiplyMatrices(cam.projectionMatrix, cam.matrixWorldInverse));
    assert.equal(batch.update(frustum), true);
    assert.equal(batch.mesh.visible, false);
    assert.equal(batch.mesh.count, 0);

    batch.dispose();
    geo.dispose();
    mat.dispose();
  });
});

describe("mergeOutlinePieces", () => {
  it("bakes world positions and mat3(m) * outlineNormal across multiple instances", () => {
    const geo = new THREE.BufferGeometry();
    geo.setAttribute("position", new THREE.Float32BufferAttribute([1, 0, 0, 0, 1, 0, 0, 0, 1], 3));
    geo.setAttribute("outlineNormal", new THREE.Float32BufferAttribute([1, 0, 0, 0, 1, 0, 0, 0, 1], 3));
    const m1 = new THREE.Matrix4().makeTranslation(10, 2, 5);
    const m2 = new THREE.Matrix4().makeRotationY(Math.PI / 2).setPosition(0, 0, 0);
    const merged = mergeOutlinePieces([{ geometry: geo, matrices: [m1, m2] }]);
    assert.ok(merged);
    const pos = merged.getAttribute("position");
    const on = merged.getAttribute("outlineNormal");
    assert.equal(pos.count, 6);
    assert.deepEqual([pos.getX(0), pos.getY(0), pos.getZ(0)], [11, 2, 5]);
    // Rotation by +90 deg around Y maps (1, 0, 0) -> (0, 0, -1).
    assert.ok(Math.abs(pos.getX(3)) < 1e-6 && Math.abs(pos.getZ(3) + 1) < 1e-6);
    assert.ok(Math.abs(on.getX(3)) < 1e-6 && Math.abs(on.getZ(3) + 1) < 1e-6);
    merged.dispose();
    geo.dispose();
  });
});
