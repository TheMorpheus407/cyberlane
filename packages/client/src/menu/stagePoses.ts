// Character-specific close-view stage poses and subtle alive idle motion for each Operative.
// Pure data and evaluation math (no DOM or WebGL) so poses stay deterministic and testable.

export type Vec3 = readonly [number, number, number];

export interface BoneMotion {
  bone: string;
  /** Sinusoidal Euler delta [rx, ry, rz] in radians added on top of the base stage pose. */
  amp: Vec3;
  /** Oscillation speed in rad/s. */
  freq: number;
  /** Phase offset in radians. */
  phase?: number;
}

export interface StagePoseDef {
  /** Hero framing yaw in radians (positive orbits to the figure's left / +X side). */
  yawRad: number;
  /** Static Euler angles [rx, ry, rz] (XYZ order, radians) per skeleton bone from rest pose. */
  bones: Record<string, Vec3>;
  /** Optional finger-bundle curl angles [leftRad, rightRad] around finger curl axis (X). */
  fingers?: readonly [number, number];
  /** Gentle periodic breathing and character micro-motion layered over the base pose. */
  motion: readonly BoneMotion[];
  /** Optional spring-tail curve [yawY, pitchX] per tail bone (YXZ order) with continuous wave. */
  tailCurve?: readonly (readonly [number, number])[];
}

export const STAGE_POSES: Partial<Record<string, StagePoseDef>> = {
  // SUDO (docs/characters/sudo.md + art/characters/splash/sudo.png): playful contrapposto with weight popped onto right leg,
  // left knee relaxed forward-out, right hand raised cheekily beside her right shoulder clear of her face & bangs,
  // left hand gently cradling her stickered cyber-tablet against her left hip, head tilted with bright gaze,
  // cybernetic tail arching tall to ear height and curling forward so the glowing 8-petal spinner ring faces camera!
  sudo: {
    yawRad: -0.10,
    bones: {
      hips: [0.02, -0.18, -0.06],
      spine: [0.01, 0.08, 0.04],
      chest: [-0.02, 0.14, 0.04],
      neck: [-0.02, -0.04, -0.02],
      head: [-0.06, -0.05, -0.08],
      rightUpperLeg: [0.04, -0.08, 0.05],
      rightLowerLeg: [0.05, 0.0, 0.0],
      rightFoot: [-0.09, 0.08, 0.01],
      leftUpperLeg: [-0.18, 0.20, -0.02],
      leftLowerLeg: [0.26, 0.0, 0.0],
      leftFoot: [-0.08, 0.14, 0.04],
      rightShoulder: [0.0, 0.06, -0.14],
      rightUpperArm: [-0.52, 0.18, 0.08],
      rightLowerArm: [-1.36, 0.12, 0.24],
      rightHand: [0.08, -0.22, -0.10],
      rightThumb: [0.22, 0.0, 0.44],
      rightThumbTip: [0.14, 0.0, 0.34],
      rightIndex: [0.0, 0.0, 0.42],
      rightIndexTip: [0.0, 0.0, 0.36],
      rightMiddle: [0.0, 0.0, 0.60],
      rightMiddleTip: [0.0, 0.0, 0.50],
      rightRing: [0.0, 0.0, 0.74],
      rightRingTip: [0.0, 0.0, 0.62],
      rightPinky: [0.0, 0.0, 0.86],
      rightPinkyTip: [0.0, 0.0, 0.70],
      // Left arm poised cleanly outward/forward of the flush hip holster so fingers never touch the tablet bezel!
      leftShoulder: [0.0, -0.04, 0.06],
      leftUpperArm: [-0.08, 0.18, 0.12],
      leftLowerArm: [-0.36, -0.10, -0.06],
      leftHand: [0.06, -0.14, 0.08],
      leftThumb: [0.16, 0.0, -0.32],
      leftThumbTip: [0.10, 0.0, -0.24],
      leftIndex: [0.0, 0.0, -0.34],
      leftIndexTip: [0.0, 0.0, -0.28],
      leftMiddle: [0.0, 0.0, -0.46],
      leftMiddleTip: [0.0, 0.0, -0.36],
      leftRing: [0.0, 0.0, -0.58],
      leftRingTip: [0.0, 0.0, -0.44],
      leftPinky: [0.0, 0.0, -0.68],
      leftPinkyTip: [0.0, 0.0, -0.52],
      skirt_f: [-0.14, 0.0, 0.0],
      skirt_fl: [-0.14, 0.0, 0.10],
      skirt_fr: [-0.08, 0.0, -0.04],
      skirt_l: [0.0, 0.0, 0.10],
      skirt_r: [0.0, 0.0, -0.05],
      skirt_bl: [0.06, 0.0, 0.06],
      skirt_br: [0.08, 0.0, -0.06],
      skirt_b: [0.08, 0.0, 0.0],
      lanyard: [0.14, 0.0, 0.03],
      holster_clip: [0.0, 0.04, 0.05],
      tablet: [0.0, 0.0, 0.0],
    },
    fingers: [0.44, 0.40],
    motion: [
      { bone: "chest", amp: [0.022, 0.008, 0.0], freq: 1.55, phase: 0.0 },
      { bone: "head", amp: [0.012, 0.018, 0.016], freq: 1.05, phase: 0.9 },
      { bone: "rightHand", amp: [0.020, 0.014, 0.016], freq: 1.55, phase: 0.5 },
      { bone: "leftLowerArm", amp: [0.014, 0.0, 0.008], freq: 1.55, phase: 1.4 },
      { bone: "lanyard", amp: [0.026, 0.0, 0.024], freq: 1.55, phase: 0.8 },
    ],
    // Smooth 16-bone splash image S-curve arching gracefully to her right, rising cleanly to ear height (~1.58 m) and curling back inward so the entire tail + 8-spoke spinner stay comfortably framed!
    tailCurve: [
      [-0.36, 0.04],
      [-0.26, 0.09],
      [-0.14, 0.13],
      [-0.02, 0.16],
      [0.08, 0.17],
      [0.16, 0.16],
      [0.20, 0.14],
      [0.22, 0.10],
      [0.22, 0.05],
      [0.20, 0.00],
      [0.14, -0.05],
      [0.10, -0.05],
      [0.07, -0.04],
      [0.05, -0.03],
      [0.03, -0.02],
      [0.02, -0.01],
    ],
  },

  // HUSH (docs/characters/hush.md + splash image): wide immovable wall contrapposto with weight planted on right leg,
  // left foot stepped forward-wide, broad shoulders angled 3/4, head bowed gently so the 5 visor candles gaze straight out,
  // left hospital-wrapped hand resting solemnly across his chest vigil-style, right hydraulic fist calm beside his cranes.
  hush: {
    yawRad: 0.08,
    bones: {
      hips: [0.02, 0.16, -0.02],
      spine: [0.02, -0.04, 0.02],
      chest: [0.03, -0.08, 0.01],
      neck: [0.03, -0.04, 0.0],
      head: [0.06, -0.08, 0.02],
      rightUpperLeg: [0.05, -0.06, -0.04],
      rightLowerLeg: [0.06, 0.0, 0.0],
      rightFoot: [-0.11, -0.06, 0.05],
      leftUpperLeg: [-0.16, 0.16, 0.08],
      leftLowerLeg: [0.18, 0.0, 0.0],
      leftFoot: [-0.02, 0.10, -0.06],
      rightShoulder: [0.0, 0.0, 0.06],
      rightUpperArm: [0.10, -0.06, 0.16],
      rightLowerArm: [-0.36, -0.05, 0.04],
      rightHand: [0.04, 0.06, 0.04],
      leftShoulder: [0.0, 0.08, 0.08],
      leftUpperArm: [-0.60, -0.12, 0.12],
      leftLowerArm: [-0.84, 0.15, -1.66],
      leftHand: [-0.12, 0.24, 0.16],
    },
    fingers: [0.22, 0.55],
    motion: [
      { bone: "chest", amp: [0.020, 0.0, 0.0], freq: 1.05, phase: 0.0 },
      { bone: "head", amp: [0.010, 0.012, 0.0], freq: 0.85, phase: 0.6 },
      { bone: "leftUpperArm", amp: [0.014, 0.0, 0.008], freq: 1.05, phase: 0.3 },
      { bone: "rightLowerArm", amp: [0.015, 0.0, 0.0], freq: 1.05, phase: 1.2 },
    ],
  },
};

/** Evaluates a figure's stage pose at time `t` (seconds), returning Euler [rx, ry, rz] per bone. */
export function evaluateStagePose(figureId: string, t: number): {
  yawRad: number;
  bones: Record<string, [number, number, number]>;
  fingers: readonly [number, number];
  tailCurve?: readonly [number, number][];
} | null {
  const def = STAGE_POSES[figureId];
  if (!def) return null;
  const bones: Record<string, [number, number, number]> = {};
  for (const [name, e] of Object.entries(def.bones)) {
    bones[name] = [e[0], e[1], e[2]];
  }
  for (const m of def.motion) {
    const s = Math.sin(t * m.freq + (m.phase ?? 0));
    const cur = bones[m.bone] ?? [0, 0, 0];
    bones[m.bone] = [cur[0] + m.amp[0] * s, cur[1] + m.amp[1] * s, cur[2] + m.amp[2] * s];
  }
  let tailCurve: [number, number][] | undefined;
  if (def.tailCurve) {
    tailCurve = def.tailCurve.map(([ay, ax], i) => {
      const wave = Math.sin(t * 1.45 - i * 0.55) * (0.02 + i * 0.009);
      return [ay + wave, ax + wave * 0.7];
    });
  }
  return {
    yawRad: def.yawRad,
    bones,
    fingers: def.fingers ?? [0.25, 0.25],
    tailCurve,
  };
}
