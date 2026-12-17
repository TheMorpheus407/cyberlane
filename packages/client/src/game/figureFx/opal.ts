// OPAL visual signature: serene mannequin atomiser mist-spear, flawless oval prism flash and geometric symmetry.
import type { FigureFxProfile } from "./types.ts";

export const OPAL_FX: FigureFxProfile = {
  id: "opal",
  // Pearl-lilac iridescent accent from docs/characters/opal.md.
  accentHex: 0xdccdff,
  muzzle: {
    bone: "socket_hand_r",
    localOffset: [0, 0, 0.16],
  },
  rangedTrail: {
    bone: "socket_hand_r",
    duration: 0.24,
    width: 0.05,
    style: 0,
    sweepMode: "thrust",
    arcRadius: 1.25,
    arcHeight: 1.38,
    arcSpanDeg: 95,
    sideBias: -0.20,
  },
  meleeTrail: {
    bone: "socket_hand_r",
    duration: 0.26,
    width: 0.05,
    style: 0,
    sweepMode: "horizontal",
    arcRadius: 1.42,
    arcHeight: 1.18,
    arcSpanDeg: 155,
    sideBias: 0,
  },
  muzzleBurst: {
    kind: "ovalPrism",
    scale: 1.05,
    life: 0.20,
  },
  shot: {
    styleId: 8,
    length: 1.85,
    width: 0.42,
    wakeLength: 1.95,
    wakeWidth: 0.14,
  },
  impact: {
    kind: "ovalPrism",
    scale: 1.12,
    life: 0.26,
    ring: true,
  },
  casts: {
    line: {
      trail: { bone: "socket_hand_r", duration: 0.30, width: 0.11, style: 0, sweepMode: "thrust", arcRadius: 1.40, arcHeight: 1.36, arcSpanDeg: 95, sideBias: -0.16 },
      burst: "ovalPrism",
      burstScale: 1.05,
      life: 0.22,
    },
    cone: {
      trail: { bone: "socket_hand_r", duration: 0.32, width: 0.11, style: 0, sweepMode: "fan", arcRadius: 1.75, arcHeight: 1.22, arcSpanDeg: 155, sideBias: 0 },
      burst: "ovalPrism",
      burstScale: 1.05,
      life: 0.24,
    },
    circle: {
      trail: { bone: "socket_hand_r", duration: 0.32, width: 0.11, style: 0, sweepMode: "slam", arcRadius: 1.35, arcHeight: 1.46, arcSpanDeg: 140, sideBias: -0.16 },
      burst: "ovalPrism",
      burstScale: 1.10,
      life: 0.24,
    },
    target: {
      trail: { bone: "socket_hand_r", duration: 0.26, width: 0.11, style: 0, sweepMode: "thrust", arcRadius: 1.30, arcHeight: 1.40, arcSpanDeg: 100, sideBias: -0.22 },
      burst: "ovalPrism",
      burstScale: 1.05,
      life: 0.22,
    },
    move: {
      trail: { bone: "socket_head_top", duration: 0.28, width: 0.11, style: 0, sweepMode: "dash", arcRadius: 1.35, arcHeight: 1.35, arcSpanDeg: 75, sideBias: 0 },
      burst: "ovalPrism",
      burstScale: 0.95,
      life: 0.20,
    },
    self: {
      trail: { bone: "socket_hand_r", duration: 0.36, width: 0.11, style: 0, sweepMode: "halo", arcRadius: 1.30, arcHeight: 1.50, arcSpanDeg: 320, sideBias: 0 },
      burst: "ovalPrism",
      burstScale: 0.88,
      life: 0.24,
    },
  },
  passive: {
    chargeScale: 0.85,
    arcStyle: 0,
    arcWidth: 0.16,
    arcJitter: 0.15,
  },
  cueId: "op_atk_opal",
};
