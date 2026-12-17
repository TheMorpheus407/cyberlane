import assert from "node:assert/strict";
import { test } from "node:test";
import * as THREE from "three";
import { fallFrame, gearPower } from "../src/game/vfxElimination.ts";
import { FallenBody } from "../src/game/vfxFallenBody.ts";
import { Vfx } from "../src/game/vfx.ts";
import { Shape } from "../src/game/vfxParticle.ts";

test("contact holds, the knee gives, then the body settles with the equipment dark", () => {
  assert.deepEqual(fallFrame(0), fallFrame(0.07));
  assert.equal(fallFrame(0).contact, 1);
  assert.equal(fallFrame(0.165).sweep, 1);
  assert.ok(fallFrame(0.19).fall < fallFrame(0.28).fall);
  assert.equal(fallFrame(0.46).settle, 1);
  assert.deepEqual(fallFrame(5), fallFrame(0.46));
  assert.equal(gearPower(0), 1);
  assert.ok(gearPower(0.08) > gearPower(0.15));
  assert.ok(gearPower(0.15) > gearPower(0.25));
  assert.equal(gearPower(0.32), 0);
  assert.equal(gearPower(5), 0);
});

test("a confirmed elimination emits only airborne flakes anchored to the posed shoulder", () => {
  const scene = new THREE.Scene();
  const vfx = new Vfx(scene);
  const shoulder = new THREE.Object3D();
  shoulder.position.set(12, 1.6, 8);
  const camera = new THREE.PerspectiveCamera();
  vfx.operativeDeath(11.7, 8.1, 0xf4bdd9, shoulder);
  vfx.update(0.016, camera);
  const batch = scene.children[0] as THREE.InstancedMesh;
  assert.equal(batch.count, 1);
  assert.equal(batch.geometry.getAttribute("aParams").getX(0), Shape.GearFlakes);
  const position = batch.geometry.getAttribute("aPos");
  assert.deepEqual([position.getX(0), position.getY(0), position.getZ(0)], [12, Math.fround(1.6), 8]);
  vfx.update(0.334, camera);
  assert.equal(batch.count, 0);
  vfx.dispose();
});

test("a loading figure falls and powers down independently of other seats using its shared pose", () => {
  const base = new THREE.ShaderMaterial({ uniforms: { ledPower: { value: 1 } } });
  const group = new THREE.Group();
  const model = new THREE.Mesh(new THREE.BoxGeometry(), base);
  group.add(model);
  const body = new FallenBody(group, model, null, 10, 0xdbbb33);
  body.draw(10.02, 0.02, false);
  const recoil = model.rotation.x;
  body.draw(10.35, 0.016, false);
  assert.ok(model.rotation.x < recoil - 0.9);
  assert.equal(model.material.uniforms.ledPower.value, 0);
  assert.equal(base.uniforms.ledPower.value, 1);
  assert.equal(model.material.stencilZPass, THREE.ReplaceStencilOp);
  assert.equal(base.stencilWrite, false);
  assert.equal(body.draw(12, 0.016, false), false);
  body.dispose();
  base.dispose();
  model.geometry.dispose();
});
