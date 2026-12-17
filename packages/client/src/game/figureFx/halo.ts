// HALO visual signature: stage microphone-pistol flourish, harmonic sine soundwave ribbon & concentric ring impact.
import type { FigureFxProfile } from "./types.ts";

export const HALO_FX: FigureFxProfile = {
  id: "halo",
  // Cobalt-silver stage accent from docs/characters/halo.md.
  accentHex: 0x9ec4ff,
  muzzle: {
    bone: "socket_hand_r",
    localOffset: [0, 0, 0],
  },
  rangedTrail: {
    bone: "socket_hand_r",
    duration: 0.28,
    width: 0.24,
    style: 4,
    sweepMode: "horizontal",
    arcRadius: 1.25,
    arcHeight: 1.38,
    arcSpanDeg: 140,
    sideBias: -0.26,
  },
  meleeTrail: {
    bone: "socket_hand_r",
    duration: 0.20,
    width: 0.15,
    style: 4,
    sweepMode: "horizontal",
    arcRadius: 0.88,
    arcHeight: 0.78,
    arcSpanDeg: 92,
    sideBias: -0.55,
  },
  muzzleBurst: {
    kind: "wave",
    scale: 1.22,
    life: 0.22,
  },
  shot: {
    styleId: 5,
    length: 1.85,
    width: 0.44,
    wakeLength: 1.95,
    wakeWidth: 0.14,
  },
  impact: {
    kind: "wave",
    scale: 1.10,
    life: 0.26,
    ring: true,
  },
  casts: {
    line: {
      trail: { bone: "socket_hand_r", duration: 0.34, width: 0.26, style: 4, sweepMode: "thrust", arcRadius: 1.40, arcHeight: 1.38, arcSpanDeg: 105, sideBias: -0.18 },
      burst: "wave",
      burstScale: 1.45,
      life: 0.26,
    },
    cone: {
      trail: { bone: "socket_hand_r", duration: 0.36, width: 0.34, style: 4, sweepMode: "fan", arcRadius: 1.80, arcHeight: 1.32, arcSpanDeg: 165, sideBias: 0 },
      burst: "wave",
      burstScale: 1.45,
      life: 0.28,
    },
    circle: {
      trail: { bone: "socket_hand_r", duration: 0.44, width: 0.15, style: 4, sweepMode: "slam", arcRadius: 0.84, arcHeight: 1.12, arcSpanDeg: 118, sideBias: -0.18 },
      burst: "wave",
      burstScale: 1.40,
      life: 0.26,
    },
    target: {
      trail: { bone: "socket_hand_r", duration: 0.30, width: 0.24, style: 4, sweepMode: "thrust", arcRadius: 1.30, arcHeight: 1.42, arcSpanDeg: 115, sideBias: -0.22 },
      burst: "wave",
      burstScale: 1.35,
      life: 0.24,
    },
    move: {
      trail: { bone: "socket_hand_r", duration: 0.22, width: 0.12, style: 4, sweepMode: "dash", arcRadius: 0.52, arcHeight: 0.56, arcSpanDeg: 68, sideBias: 0 },
      burst: "wave",
      burstScale: 1.20,
      life: 0.22,
    },
    self: {
      trail: { bone: "socket_hand_r", duration: 0.46, width: 0.18, style: 4, sweepMode: "halo", arcRadius: 1.12, arcHeight: 1.24, arcSpanDeg: 300, sideBias: 0 },
      burst: "wave",
      burstScale: 1.60,
      life: 0.30,
    },
  },
  passive: {
    chargeScale: 0.85,
    arcStyle: 4,
    arcWidth: 0.17,
    arcJitter: 0.22,
  },
  cueId: "op_atk_halo",
};
