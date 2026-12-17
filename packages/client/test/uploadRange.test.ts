import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { BarLayer } from "../src/game/bars.ts";
import { Vfx } from "../src/game/vfx.ts";

describe("dynamic buffer uploads", () => {
  it("BarLayer hides mesh when empty and uploads only active bar range when non-empty", () => {
    const cam = new THREE.PerspectiveCamera(40, 16 / 9, 0.1, 100);
    const bars = new BarLayer();
    bars.begin(cam, 0.016);
    bars.end();
    const mesh = (bars as unknown as { mesh: THREE.InstancedMesh }).mesh;
    assert.equal(mesh.visible, false);
    assert.equal(mesh.count, 0);
    const vEmpty = mesh.instanceMatrix.version;
    bars.begin(cam, 0.016);
    bars.end();
    assert.equal(mesh.instanceMatrix.version, vEmpty);

    bars.begin(cam, 0.016);
    bars.add(1, 2, 3, 1.2, 0.14, 0.75, 0xff4f9a);
    bars.add(4, 2, 5, 1.2, 0.14, 0.5, 0xd8f53a);
    bars.end();
    assert.equal(mesh.visible, true);
    assert.equal(mesh.count, 2);
    assert.deepEqual(mesh.instanceMatrix.updateRanges, [{ start: 0, count: 32 }]);
    bars.dispose();
  });

  it("Vfx hides mesh when empty and skips attribute uploads", () => {
    const scene = new THREE.Scene();
    const cam = new THREE.PerspectiveCamera(40, 16 / 9, 0.1, 100);
    const vfx = new Vfx(scene);
    const mesh = scene.children[0] as THREE.InstancedMesh;
    const aPos = mesh.geometry.getAttribute("aPos") as THREE.InstancedBufferAttribute;
    const v0 = aPos.version;
    vfx.update(0.016, cam);
    assert.equal(mesh.visible, false);
    assert.equal(mesh.count, 0);
    assert.equal(aPos.version, v0);

    vfx.muzzle(0, 1, 0, 1, 0, 0xff4f9a);
    vfx.update(0.016, cam);
    assert.equal(mesh.visible, true);
    assert.equal(mesh.count, 3);
    assert.deepEqual(aPos.updateRanges, [{ start: 0, count: 9 }]);
    vfx.dispose();
  });
});
