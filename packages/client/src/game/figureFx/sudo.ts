// SUDO visual signature: cybernetic cat tail whip over the right shoulder, 8-segment loading spinner muzzle & impact.
import type { FigureFxProfile } from "./types.ts";

export const SUDO_FX: FigureFxProfile = {
  id: "sudo",
  // Apricot hair/lining accent from docs/characters/sudo.md (team colour stays primary).
  accentHex: 0xffb482,
  muzzle: {
    bone: "spring_tail_end",
    localOffset: [0, 0, 0],
  },
  // Sleek tapered anime whip crescent following SUDO's 16-bone tail spinner cleanly below the health bar.
  rangedTrail: {
    bone: "spring_tail_end",
    duration: 0.30,
    width: 0.145,
    style: 0,
    sweepMode: "overhead",
    arcRadius: 0.96,
    arcHeight: 1.32,
    arcSpanDeg: 148,
    sideBias: -0.34,
  },
  meleeTrail: {
    bone: "spring_tail_end",
    duration: 0.28,
    width: 0.165,
    style: 0,
    sweepMode: "horizontal",
    arcRadius: 1.12,
    arcHeight: 1.04,
    arcSpanDeg: 155,
    sideBias: 0,
  },
  muzzleBurst: {
    kind: "spinner",
    scale: 0.58,
    life: 0.14,
  },
  shot: {
    styleId: 0,
    length: 3.15,
    width: 0.68,
    wakeLength: 2.25,
    wakeWidth: 0.22,
  },
  impact: {
    kind: "spinner",
    scale: 0.8,
    life: 0.2,
    ring: true,
  },
  casts: {
    line: {
      trail: { bone: "spring_tail_end", duration: 0.34, width: 0.28, style: 0, sweepMode: "overhead", arcRadius: 1.45, arcHeight: 1.55, arcSpanDeg: 170, sideBias: -0.08 },
      burst: "spinner",
      burstScale: 1.45,
      life: 0.26,
    },
    cone: {
      trail: { bone: "spring_tail_end", duration: 0.36, width: 0.34, style: 0, sweepMode: "fan", arcRadius: 1.85, arcHeight: 1.35, arcSpanDeg: 165, sideBias: 0 },
      burst: "spinner",
      burstScale: 1.4,
      life: 0.28,
    },
    circle: {
      trail: { bone: "spring_tail_end", duration: 0.36, width: 0.28, style: 0, sweepMode: "slam", arcRadius: 1.45, arcHeight: 1.50, arcSpanDeg: 160, sideBias: -0.18 },
      burst: "spinner",
      burstScale: 1.35,
      life: 0.26,
    },
    target: {
      trail: { bone: "spring_tail_end", duration: 0.30, width: 0.24, style: 0, sweepMode: "overhead", arcRadius: 1.30, arcHeight: 1.38, arcSpanDeg: 135, sideBias: -0.32 },
      burst: "spinner",
      burstScale: 1.30,
      life: 0.24,
    },
    move: {
      trail: { bone: "spring_tail_end", duration: 0.32, width: 0.24, style: 0, sweepMode: "dash", arcRadius: 1.35, arcHeight: 0.95, arcSpanDeg: 80, sideBias: 0 },
      burst: "spinner",
      burstScale: 1.10,
      life: 0.22,
    },
    self: {
      trail: { bone: "spring_tail_end", duration: 0.40, width: 0.28, style: 0, sweepMode: "halo", arcRadius: 1.25, arcHeight: 1.62, arcSpanDeg: 310, sideBias: 0 },
      burst: "spinner",
      burstScale: 1.55,
      life: 0.30,
    },
  },
  passive: {
    chargeScale: 0.85,
    arcStyle: 2,
    arcWidth: 0.17,
    arcJitter: 0.30,
  },
  cueId: "op_atk_sudo",
};
