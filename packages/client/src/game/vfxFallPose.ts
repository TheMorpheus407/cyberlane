import * as THREE from "three";
import type { fallFrame } from "./vfxElimination.ts";

// Joint-local radians for the recoil and the unsupported fall, relative to the figure's skinned pose.
// The shoulders counterturn, one arm cuts across the ribs and the other opens to catch the landing.
const DRAWING = [
  ["spine", [-0.25, 0.20, -0.16], [0.05, -0.16, 0.12]],
  ["head", [-0.12, -0.28, 0.11], [0.18, 0.12, -0.08]],
  ["rightUpperArm", [-0.46, -0.22, -0.30], [0.26, 0.15, -0.64]],
  ["leftUpperArm", [0.18, 0.10, 0.48], [-0.29, -0.18, 0.36]],
  ["rightLowerArm", [-0.43, 0.03, 0.15], [0.15, 0.10, -0.20]],
  ["leftUpperLeg", [-0.12, 0.03, 0.04], [-0.42, 0.03, 0.15]],
  ["leftLowerLeg", [0.12, 0, 0], [0.58, 0, 0]],
] as const;

export class FallPose {
  private readonly joints: {
    bone: THREE.Object3D; base: THREE.Quaternion;
    recoil: THREE.Quaternion; swing: THREE.Quaternion;
  }[] = [];
  private readonly turn = new THREE.Quaternion();

  constructor(model: THREE.Object3D) {
    for (const [name, recoil, swing] of DRAWING) {
      const bone = model.getObjectByName(name);
      if (bone) this.joints.push({ bone, base: bone.quaternion.clone(),
        recoil: new THREE.Quaternion().setFromEuler(new THREE.Euler(...recoil)),
        swing: new THREE.Quaternion().setFromEuler(new THREE.Euler(...swing)) });
    }
  }

  beforeMixer(): void {
    // A held animation key may skip writing its bone again on the next frame.
    for (const { bone, base } of this.joints) bone.quaternion.copy(base);
  }

  draw(pose: ReturnType<typeof fallFrame>): void {
    for (const { bone, base, recoil, swing } of this.joints) {
      base.copy(bone.quaternion);
      bone.quaternion.multiply(this.turn.identity().slerp(recoil, pose.contact));
      bone.quaternion.multiply(this.turn.identity().slerp(swing, pose.sweep));
    }
  }
}
