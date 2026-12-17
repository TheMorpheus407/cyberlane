// MAGPIE visual signature: giant shark-arm DOLORES heave, jagged sawtooth arc, scrap sparks and crooked chevrons.
import type { FigureFxProfile } from "./types.ts";

export const MAGPIE_FX: FigureFxProfile = {
  id: "magpie",
  // Rust orange welding-spark accent from docs/characters/magpie.md.
  accentHex: 0xf2873d,
  muzzle: {
    bone: "socket_hand_r",
    localOffset: [0, 0, 0],
  },
  rangedTrail: {
    bone: "socket_hand_r",
    duration: 0.3,
    width: 0.34,
    style: 5,
    sweepMode: "horizontal",
    arcRadius: 1.32,
    arcHeight: 1.18,
    arcSpanDeg: 135,
    sideBias: -0.28,
  },
  meleeTrail: {
    bone: "socket_hand_r",
    duration: 0.34,
    width: 0.4,
    style: 5,
    sweepMode: "horizontal",
    arcRadius: 1.55,
    arcHeight: 1.12,
    arcSpanDeg: 160,
    sideBias: -0.15,
  },
  muzzleBurst: {
    kind: "sawtooth",
    scale: 0.85,
    life: 0.16,
  },
  shot: {
    styleId: 3,
    length: 1.65,
    width: 0.40,
    wakeLength: 1.6,
    wakeWidth: 0.14,
  },
  impact: {
    kind: "sawtooth",
    scale: 0.95,
    life: 0.22,
    ring: true,
  },
  casts: {
    line: {
      trail: { bone: "socket_hand_r", duration: 0.28, width: 0.22, style: 5, sweepMode: "thrust", arcRadius: 1.40, arcHeight: 1.18, arcSpanDeg: 100, sideBias: -0.20 },
      burst: "sawtooth",
      burstScale: 0.92,
      life: 0.20,
    },
    cone: {
      trail: { bone: "socket_hand_r", duration: 0.30, width: 0.25, style: 5, sweepMode: "fan", arcRadius: 1.72, arcHeight: 1.15, arcSpanDeg: 155, sideBias: 0 },
      burst: "sawtooth",
      burstScale: 0.90,
      life: 0.20,
    },
    circle: {
      trail: { bone: "socket_hand_r", duration: 0.30, width: 0.24, style: 5, sweepMode: "slam", arcRadius: 1.42, arcHeight: 1.30, arcSpanDeg: 145, sideBias: -0.16 },
      burst: "sawtooth",
      burstScale: 0.90,
      life: 0.20,
    },
    target: {
      trail: { bone: "socket_hand_r", duration: 0.24, width: 0.20, style: 5, sweepMode: "horizontal", arcRadius: 1.28, arcHeight: 1.18, arcSpanDeg: 120, sideBias: -0.24 },
      burst: "sawtooth",
      burstScale: 0.84,
      life: 0.18,
    },
    move: {
      trail: { bone: "socket_hand_r", duration: 0.26, width: 0.23, style: 5, sweepMode: "dash", arcRadius: 1.32, arcHeight: 1.05, arcSpanDeg: 80, sideBias: -0.14 },
      burst: "sawtooth",
      burstScale: 0.82,
      life: 0.18,
    },
    self: {
      trail: { bone: "socket_hand_r", duration: 0.34, width: 0.22, style: 5, sweepMode: "halo", arcRadius: 1.28, arcHeight: 1.24, arcSpanDeg: 280, sideBias: 0 },
      burst: "sawtooth",
      burstScale: 0.96,
      life: 0.22,
    },
  },
  passive: {
    chargeScale: 0.95,
    arcStyle: 2,
    arcWidth: 0.19,
    arcJitter: 0.34,
  },
  cueId: "op_atk_magpie",
};
