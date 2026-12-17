// OMA visual signature: precision walking-cane thrust & blueprint stamp, drafting ruler ticks and crisp engineering crosshair.
import type { FigureFxProfile } from "./types.ts";

export const OMA_FX: FigureFxProfile = {
  id: "oma",
  // Sky-blue & cream drafting accent from docs/characters/oma.md.
  accentHex: 0xaad8ff,
  muzzle: {
    bone: "cane_tip",
    localOffset: [0, 0, 0],
  },
  rangedTrail: {
    bone: "cane_tip",
    duration: 0.20,
    width: 0.11,
    style: 3,
    sweepMode: "thrust",
    arcRadius: 0.98,
    arcHeight: 0.86,
    arcSpanDeg: 65,
    sideBias: -0.18,
  },
  meleeTrail: {
    bone: "cane_tip",
    duration: 0.24,
    width: 0.18,
    style: 3,
    sweepMode: "slam",
    arcRadius: 0.88,
    arcHeight: 0.68,
    arcSpanDeg: 155,
    sideBias: -0.14,
  },
  muzzleBurst: {
    kind: "caliper",
    scale: 0.72,
    life: 0.16,
  },
  shot: {
    styleId: 7,
    length: 1.95,
    width: 0.36,
    wakeLength: 2.0,
    wakeWidth: 0.12,
  },
  impact: {
    kind: "caliper",
    scale: 1.0,
    life: 0.22,
    ring: true,
  },
  casts: {
    line: {
      trail: { bone: "cane_tip", duration: 0.24, width: 0.11, style: 3, sweepMode: "thrust", arcRadius: 1.06, arcHeight: 0.86, arcSpanDeg: 65, sideBias: -0.16 },
      burst: "caliper",
      burstScale: 0.86,
      life: 0.20,
    },
    cone: {
      trail: { bone: "cane_tip", duration: 0.28, width: 0.16, style: 3, sweepMode: "fan", arcRadius: 1.08, arcHeight: 0.56, arcSpanDeg: 122, sideBias: -0.06 },
      burst: "caliper",
      burstScale: 1.10,
      life: 0.24,
    },
    circle: {
      trail: { bone: "cane_tip", duration: 0.28, width: 0.16, style: 3, sweepMode: "slam", arcRadius: 0.94, arcHeight: 0.56, arcSpanDeg: 165, sideBias: -0.14 },
      burst: "caliper",
      burstScale: 1.15,
      life: 0.24,
    },
    target: {
      trail: { bone: "cane_tip", duration: 0.26, width: 0.16, style: 3, sweepMode: "thrust", arcRadius: 0.92, arcHeight: 0.78, arcSpanDeg: 65, sideBias: -0.12 },
      burst: "caliper",
      burstScale: 1.15,
      life: 0.22,
    },
    move: {
      trail: { bone: "cane_tip", duration: 0.32, width: 0.22, style: 3, sweepMode: "dash", arcRadius: 1.25, arcHeight: 0.65, arcSpanDeg: 70, sideBias: 0 },
      burst: "caliper",
      burstScale: 1.15,
      life: 0.22,
    },
    self: {
      trail: { bone: "cane_tip", duration: 0.42, width: 0.24, style: 3, sweepMode: "halo", arcRadius: 1.32, arcHeight: 0.82, arcSpanDeg: 320, sideBias: 0 },
      burst: "caliper",
      burstScale: 1.45,
      life: 0.28,
    },
  },
  passive: {
    chargeScale: 0.80,
    arcStyle: 3,
    arcWidth: 0.14,
    arcJitter: 0.14,
  },
  cueId: "op_atk_oma",
};
