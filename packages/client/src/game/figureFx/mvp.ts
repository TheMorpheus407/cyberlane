// MVP visual signature: clockwork ballerina music-box forearm flourish, spinning wind-up key & toothed brass gear rings.
import type { FigureFxProfile } from "./types.ts";

export const MVP_FX: FigureFxProfile = {
  id: "mvp",
  // Polished brass accent from docs/characters/mvp.md.
  accentHex: 0xebc76a,
  muzzle: {
    bone: "socket_hand_r",
    localOffset: [0, 0, 0],
  },
  rangedTrail: {
    bone: "socket_hand_r",
    duration: 0.26,
    width: 0.14,
    style: 0,
    sweepMode: "overhead",
    arcRadius: 0.96,
    arcHeight: 1.32,
    arcSpanDeg: 135,
    sideBias: -0.22,
  },
  meleeTrail: {
    bone: "socket_hand_r",
    duration: 0.24,
    width: 0.155,
    style: 0,
    sweepMode: "horizontal",
    arcRadius: 1.02,
    arcHeight: 1.04,
    arcSpanDeg: 215,
    sideBias: 0,
  },
  muzzleBurst: {
    kind: "gear",
    scale: 0.54,
    life: 0.14,
  },
  shot: {
    styleId: 9,
    length: 1.85,
    width: 0.44,
    wakeLength: 1.95,
    wakeWidth: 0.15,
  },
  impact: {
    kind: "gear",
    scale: 1.15,
    life: 0.28,
    ring: true,
  },
  casts: {
    line: {
      trail: { bone: "socket_hand_r", duration: 0.28, width: 0.15, style: 4, sweepMode: "thrust", arcRadius: 1.25, arcHeight: 1.32, arcSpanDeg: 110, sideBias: -0.14 },
      burst: "gear",
      burstScale: 0.85,
      life: 0.20,
    },
    cone: {
      trail: { bone: "socket_hand_r", duration: 0.30, width: 0.18, style: 0, sweepMode: "fan", arcRadius: 1.38, arcHeight: 1.22, arcSpanDeg: 165, sideBias: 0 },
      burst: "gear",
      burstScale: 0.78,
      life: 0.20,
    },
    circle: {
      trail: { bone: "socket_hand_r", duration: 0.30, width: 0.16, style: 0, sweepMode: "slam", arcRadius: 1.15, arcHeight: 1.34, arcSpanDeg: 145, sideBias: -0.14 },
      burst: "gear",
      burstScale: 0.78,
      life: 0.20,
    },
    target: {
      trail: { bone: "socket_hand_r", duration: 0.24, width: 0.13, style: 0, sweepMode: "thrust", arcRadius: 0.96, arcHeight: 1.18, arcSpanDeg: 105, sideBias: -0.14 },
      burst: "gear",
      burstScale: 0.68,
      life: 0.18,
    },
    move: {
      trail: { bone: "windup_key", duration: 0.22, width: 0.125, style: 4, sweepMode: "dash", arcRadius: 0.62, arcHeight: 0.98, arcSpanDeg: 75, sideBias: 0 },
      burst: "gear",
      burstScale: 0.70,
      life: 0.18,
    },
    self: {
      trail: { bone: "socket_hand_r", duration: 0.34, width: 0.15, style: 0, sweepMode: "halo", arcRadius: 1.06, arcHeight: 1.48, arcSpanDeg: 320, sideBias: 0 },
      burst: "gear",
      burstScale: 0.74,
      life: 0.20,
    },
  },
  passive: {
    chargeScale: 0.88,
    arcStyle: 4,
    arcWidth: 0.17,
    arcJitter: 0.22,
  },
  cueId: "op_atk_mvp",
};
