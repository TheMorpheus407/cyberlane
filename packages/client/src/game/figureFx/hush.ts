// HUSH visual signature: heavy hydraulic forearm monolith punch, solemn rectangular shock bars and five candle sparks.
import type { FigureFxProfile } from "./types.ts";

// His effects kit (`hushFx/`) draws his strokes, his shot and his impacts; of this older profile the muzzle anchor and the
// sound cue are still read. Its trails stay planned, for the timing hooks that hang on them, and are not drawn (his kit
// replaces "handTrails").
export const HUSH_FX: FigureFxProfile = {
  id: "hush",
  // Warm bone-white accent from docs/characters/hush.md.
  accentHex: 0xede6d8,
  muzzle: {
    // The muzzle at the front of his right forearm; a figure without that socket answers with its right hand.
    bone: "socket_emitter",
    localOffset: [0, 0, 0.04],
  },
  rangedTrail: {
    bone: "socket_hand_r",
    duration: 0.22,
    width: 0.18,
    style: 1,
    sweepMode: "thrust",
    arcRadius: 1.08,
    arcHeight: 1.42,
    arcSpanDeg: 80,
    sideBias: -0.26,
  },
  meleeTrail: {
    bone: "socket_hand_r",
    duration: 0.28,
    width: 0.17,
    style: 1,
    sweepMode: "slam",
    arcRadius: 1.05,
    arcHeight: 1.42,
    arcSpanDeg: 110,
    sideBias: -0.10,
    trackBone: true,
  },
  muzzleBurst: {
    kind: "slab",
    scale: 0.72,
    life: 0.17,
  },
  shot: {
    styleId: 1,
    length: 1.65,
    width: 0.42,
    wakeLength: 1.5,
    wakeWidth: 0.15,
  },
  impact: {
    kind: "slab",
    scale: 1.05,
    life: 0.24,
    ring: true,
  },
  casts: {
    line: {
      trail: { bone: "socket_hand_r", duration: 0.26, width: 0.18, style: 1, sweepMode: "thrust", arcRadius: 1.24, arcHeight: 1.42, arcSpanDeg: 75, sideBias: -0.12 },
      burst: "slab",
      burstScale: 0.80,
      life: 0.20,
    },
    cone: {
      trail: { bone: "socket_hand_r", duration: 0.32, width: 0.26, style: 1, sweepMode: "fan", arcRadius: 1.55, arcHeight: 1.38, arcSpanDeg: 140, sideBias: 0 },
      burst: "slab",
      burstScale: 0.86,
      life: 0.22,
    },
    circle: {
      trail: { bone: "socket_hand_r", duration: 0.34, width: 0.24, style: 1, sweepMode: "slam", arcRadius: 1.32, arcHeight: 1.48, arcSpanDeg: 140, sideBias: -0.18 },
      burst: "slab",
      burstScale: 0.86,
      life: 0.24,
    },
    target: {
      trail: { bone: "socket_hand_r", duration: 0.26, width: 0.22, style: 1, sweepMode: "thrust", arcRadius: 1.24, arcHeight: 1.42, arcSpanDeg: 80, sideBias: -0.22 },
      burst: "slab",
      burstScale: 0.82,
      life: 0.20,
    },
    move: {
      trail: { bone: "socket_hand_r", duration: 0.28, width: 0.22, style: 1, sweepMode: "dash", arcRadius: 1.05, arcHeight: 1.22, arcSpanDeg: 70, sideBias: 0 },
      burst: "slab",
      burstScale: 0.78,
      life: 0.20,
    },
    self: {
      trail: { bone: "socket_hand_r", duration: 0.38, width: 0.24, style: 1, sweepMode: "halo", arcRadius: 1.20, arcHeight: 1.42, arcSpanDeg: 270, sideBias: 0 },
      burst: "slab",
      burstScale: 0.90,
      life: 0.24,
    },
  },
  passive: {
    chargeScale: 0.95,
    arcStyle: 1,
    arcWidth: 0.20,
    arcJitter: 0.16,
  },
  cueId: "op_atk_hush",
};
