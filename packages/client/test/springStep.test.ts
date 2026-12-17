import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { SpringChain } from "../src/game/spring.ts";

// A hanging chain of three joints with a body sphere in its way, swung by a moving, turning root for 40 steps: once as a
// free spring, once on its animated path. The poses were recorded before the colliders' world transforms were reused
// within one check; they must stay bit for bit what they were.
function swing(followAnimatedPath: boolean): number[] {
  const root = new THREE.Bone();
  const body = new THREE.Bone();
  body.position.set(0, -0.3, 0.12);
  root.add(body);
  const bones = [root];
  for (let i = 0; i < 4; i++) {
    const b = new THREE.Bone();
    b.position.set(0, -0.15, 0.01 * i);
    bones[bones.length - 1].add(b);
    bones.push(b);
  }
  const top = new THREE.Bone();
  top.add(root);
  const colliders = [{ bone: body, offset: new THREE.Vector3(0, 0.02, 0), radius: 0.12 }];
  const chain = new SpringChain(bones.slice(1), { stiffness: 0.2, drag: 0.3, gravity: 0.4, radius: 0.03, maxAngle: 0.9, maxJointBend: 0.5, followAnimatedPath }, colliders);
  top.updateMatrixWorld(true);
  chain.reset();
  for (let s = 0; s < 40; s++) {
    top.position.set(Math.sin(s * 0.3) * 0.4, 0, s * 0.05);
    top.rotation.y = s * 0.2;
    chain.beforeMixer();
    bones[2].quaternion.setFromEuler(new THREE.Euler(Math.sin(s * 0.5) * 0.6, 0, 0.2));
    chain.afterMixer();
    top.updateMatrixWorld(true);
    chain.step(1 / 60);
  }
  return chain.joints.flatMap((j) => j.bone.quaternion.toArray());
}

const FREE = [0.6220707708014561, 0.051242908640745474, 0.7686436296111822, 0.13996103417260983, 0.12926382756743088, -0.02116280115049855, 0.05660894149779698, 0.9897668546039419, -0.03379084959128646, -0.004970584141368605, -0.02485292070684303, 0.9991075037800147];
const PATH = [0.9992419707919434, -4.0312459379293976e-16, -6.046868906894097e-15, 0.038929215350850456, 0.17976186552951315, -0.01803634783137256, 0.09819063721294881, 0.9786311667947071, 0, 0, 0, 1];

describe("spring step", () => {
  it("swings a free chain around a collider exactly as recorded", () => {
    assert.deepEqual(swing(false), FREE);
  });

  it("keeps a chain on its animated path around a collider exactly as recorded", () => {
    assert.deepEqual(swing(true), PATH);
  });
});
