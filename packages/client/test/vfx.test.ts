// The effect layer (src/game/vfx.ts) without a browser: what it writes into its instance buffers.
import assert from "node:assert/strict";
import { test } from "node:test";
import * as THREE from "three";
import { hitScale } from "../src/game/hitFeedbackModel.ts";
import { Vfx } from "../src/game/vfx.ts";

function setup(): { vfx: Vfx; mesh: THREE.InstancedMesh; camera: THREE.PerspectiveCamera } {
  const scene = new THREE.Scene();
  const vfx = new Vfx(scene);
  const mesh = scene.children[0] as THREE.InstancedMesh;
  const camera = new THREE.PerspectiveCamera(35, 16 / 9, 1, 400);
  camera.position.set(50, 19, 65);
  camera.lookAt(50, 0, 50);
  camera.updateMatrixWorld();
  return { vfx, mesh, camera };
}

function finite(mesh: THREE.InstancedMesh): boolean {
  for (const name of ["aPos", "aAxisX", "aAxisY", "aColor", "aParams"]) {
    const a = mesh.geometry.getAttribute(name) as THREE.InstancedBufferAttribute;
    for (let i = 0; i < mesh.count * a.itemSize; i++) if (!Number.isFinite(a.array[i])) return false;
  }
  return true;
}

test("a hit without a direction still has axes (no NaN in the buffers)", () => {
  const { vfx, mesh, camera } = setup();
  // The attacker stands exactly where the target does: damage a unit does to itself.
  const hit = hitScale(20, 100, "personal", false);
  for (const delivery of ["area", "target", "line"] as const) vfx.contact(50, 1, 50, 0, 0, 0xff4f9a, hit, delivery, true);
  vfx.update(0.016, camera);
  assert.ok(mesh.count >= 5, `particles drawn: ${mesh.count}`);
  assert.ok(finite(mesh), "every instance value is finite");
  const ax = mesh.geometry.getAttribute("aAxisX") as THREE.InstancedBufferAttribute;
  const ay = mesh.geometry.getAttribute("aAxisY") as THREE.InstancedBufferAttribute;
  for (let i = 0; i < mesh.count; i++) {
    assert.ok(Math.hypot(ax.getX(i), ax.getY(i), ax.getZ(i)) > 1e-3, `instance ${i} has a first axis`);
    assert.ok(Math.hypot(ay.getX(i), ay.getY(i), ay.getZ(i)) > 1e-3, `instance ${i} has a second axis`);
  }
});

test("a ribbon seen end-on keeps a width", () => {
  const { vfx, mesh, camera } = setup();
  // The direction points straight at the camera.
  const d = new THREE.Vector3().subVectors(camera.position, new THREE.Vector3(50, 1, 50));
  vfx.muzzle(50, 1, 50, d.x, d.z, 0xff4f9a);
  vfx.trail(7, 50, 1, 50, 0xff4f9a);
  vfx.trail(7, 50 + d.x * 0.01, 1 + d.y * 0.01, 50 + d.z * 0.01, 0xff4f9a);
  vfx.update(0.016, camera);
  assert.ok(mesh.count >= 2);
  assert.ok(finite(mesh));
});

test("the contact core and its directional sparks share the supplied surface point and source colour", () => {
  const { vfx, mesh, camera } = setup();
  vfx.contact(10, 1, 10, 1, 0, 0xff4f9a, hitScale(20,100,"personal",false), "line", false);
  vfx.update(0.016,camera);
  const c = mesh.geometry.getAttribute("aColor");
  const origin = mesh.geometry.getAttribute("aPos");
  assert.ok(c.getX(0) > c.getY(0) && c.getZ(0) > c.getY(0));
  assert.equal(mesh.count, 2);
  const axis = mesh.geometry.getAttribute("aAxisX");
  const params = mesh.geometry.getAttribute("aParams");
  for (let i=0; i<mesh.count; i++) {
    const splinters = params.getX(i) === 11;
    // The directional fan has its entry crease at -0.74 along its local X axis.
    const surfaceX = origin.getX(i) - (splinters ? 0.74 * axis.getX(i) : 0);
    assert.ok(Math.abs(surfaceX - 10) < 1e-5);
    assert.deepEqual([origin.getY(i), origin.getZ(i)], [1, 10]);
    if (splinters) assert.ok(axis.getX(i) > 0 && axis.getZ(i) === 0);
  }
  vfx.update(0.086,camera);
  assert.equal(mesh.count, 1);
});

test("effects end: nothing is left after their lives, and the pool never grows past its capacity", () => {
  const { vfx, mesh, camera } = setup();
  for (let i = 0; i < 400; i++) vfx.operativeDeath(i, i, 0xff4f9a);
  vfx.update(0.016, camera);
  assert.ok(mesh.count <= 640, `drawn ${mesh.count}`);
  assert.ok(vfx.alive <= 640);
  vfx.objective("node", 5, 5, 0xd8f53a, 2, false);
  vfx.respawn(5, 5, 0xd8f53a);
  vfx.pickup(5, 5);
  vfx.purchase(5, 5);
  for (let i = 0; i < 200; i++) vfx.update(0.016, camera);
  assert.equal(vfx.alive, 0);
  assert.equal(mesh.count, 0);
});
