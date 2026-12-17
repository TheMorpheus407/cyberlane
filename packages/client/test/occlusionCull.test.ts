import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { OccluderGrid, type Aabb } from "../src/game/render/occlusionCull.ts";

function makeMatchCamera(focusX: number, focusZ: number): { cam: THREE.PerspectiveCamera; viewProj: THREE.Matrix4 } {
  const cam = new THREE.PerspectiveCamera(40, 1600 / 900, 0.5, 200);
  cam.position.set(focusX, 20, focusZ + 14);
  cam.lookAt(focusX, 0, focusZ);
  cam.updateMatrixWorld(true);
  cam.updateProjectionMatrix();
  const viewProj = new THREE.Matrix4().multiplyMatrices(cam.projectionMatrix, cam.matrixWorldInverse);
  return { cam, viewProj };
}

describe("occlusionCull", () => {
  it("returns false on an open lane when buildings stand behind or beside the Operative", () => {
    const grid = new OccluderGrid(240, 150);
    // North sidewalk building (farther from camera than the Operative at z=120).
    grid.addBox(92, 0, 108, 108, 12, 114);
    // Distant south building off to the left.
    grid.addBox(70, 0, 128, 80, 10, 134);
    const { cam, viewProj } = makeMatchCamera(100, 120);
    const occluded = grid.isPotentiallyOccluded(
      100, 120, 0.55, cam.position.x, cam.position.y, cam.position.z, cam.matrixWorldInverse, viewProj, 1600, 900, 12, [], 0,
    );
    assert.equal(occluded, false);
  });

  it("returns true when a south building stands between the camera and the Operative", () => {
    const grid = new OccluderGrid(240, 150);
    // South building right in front of the Operative (between z=120 and camera at z=134).
    grid.addBox(96, 0, 123, 104, 8, 129);
    const { cam, viewProj } = makeMatchCamera(100, 120);
    const occluded = grid.isPotentiallyOccluded(
      100, 120, 0.55, cam.position.x, cam.position.y, cam.position.z, cam.matrixWorldInverse, viewProj, 1600, 900, 12, [], 0,
    );
    assert.equal(occluded, true);
  });

  it("returns true when a dynamic structure stands in front of the Operative", () => {
    const grid = new OccluderGrid(240, 150);
    const { cam, viewProj } = makeMatchCamera(100, 120);
    const dyn: Aabb[] = [{ minX: 98, minY: 0, minZ: 121.5, maxX: 102, maxY: 6, maxZ: 125.5 }];
    const occluded = grid.isPotentiallyOccluded(
      100, 120, 0.55, cam.position.x, cam.position.y, cam.position.z, cam.matrixWorldInverse, viewProj, 1600, 900, 12, dyn, 1,
    );
    assert.equal(occluded, true);
  });

  it("returns false when a south building below the camera straddles the near plane without covering the Operative", () => {
    const grid = new OccluderGrid(240, 150);
    // Building directly below/behind the camera (z=131..142 while camera is at z=134, y=20 looking at z=120).
    grid.addBox(94, 0, 131, 106, 6, 142);
    const { cam, viewProj } = makeMatchCamera(100, 120);
    const occluded = grid.isPotentiallyOccluded(
      100, 120, 0.55, cam.position.x, cam.position.y, cam.position.z, cam.matrixWorldInverse, viewProj, 1600, 900, 12, [], 0,
    );
    assert.equal(occluded, false);
  });

  it("ignores flat ground occluders wholly below y = 0.10", () => {
    const grid = new OccluderGrid(240, 150);
    grid.addBox(95, 0, 121, 105, 0.08, 128);
    assert.equal(grid.size, 0);
  });
});
