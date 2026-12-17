// VOLTY visual signature: oversized foam drink-can blast, electric zigzag bolt, fizzy pressurized pop.
import type { FigureFxProfile } from "./types.ts";

export const VOLTY_FX: FigureFxProfile = {
  id: "volty",
  // Higgsfield's lime thinned almost to white (docs/characters/volty.md); the full lime is a team's colour.
  accentHex: 0xecffa8,
  muzzle: {
    bone: "socket_hand_r",
    localOffset: [0, 0, 0.30],
  },
  rangedTrail: {
    bone: "socket_hand_r",
    duration: 0.28,
    width: 0.28,
    style: 2,
    sweepMode: "horizontal",
    arcRadius: 1.25,
    arcHeight: 1.10,
    arcSpanDeg: 135,
    sideBias: -0.34,
  },
  meleeTrail: {
    bone: "socket_hand_r",
    duration: 0.30,
    width: 0.36,
    style: 2,
    sweepMode: "horizontal",
    arcRadius: 1.45,
    arcHeight: 1.05,
    arcSpanDeg: 165,
    sideBias: 0,
  },
  muzzleBurst: {
    kind: "zigzag",
    scale: 1.30,
    life: 0.22,
  },
  shot: {
    styleId: 4,
    length: 1.80,
    width: 0.46,
    wakeLength: 1.85,
    wakeWidth: 0.16,
  },
  impact: {
    kind: "zigzag",
    scale: 1.15,
    life: 0.26,
    ring: true,
  },
  casts: {
    line: {
      trail: { bone: "socket_hand_r", duration: 0.34, width: 0.30, style: 2, sweepMode: "thrust", arcRadius: 1.35, arcHeight: 1.12, arcSpanDeg: 105, sideBias: -0.18 },
      burst: "zigzag",
      burstScale: 1.45,
      life: 0.26,
    },
    cone: {
      trail: { bone: "socket_hand_r", duration: 0.36, width: 0.36, style: 2, sweepMode: "fan", arcRadius: 1.75, arcHeight: 1.15, arcSpanDeg: 165, sideBias: 0 },
      burst: "zigzag",
      burstScale: 1.45,
      life: 0.28,
    },
    circle: {
      trail: { bone: "socket_hand_r", duration: 0.36, width: 0.30, style: 2, sweepMode: "slam", arcRadius: 1.35, arcHeight: 1.45, arcSpanDeg: 155, sideBias: -0.16 },
      burst: "zigzag",
      burstScale: 1.40,
      life: 0.28,
    },
    target: {
      trail: { bone: "socket_hand_r", duration: 0.30, width: 0.26, style: 2, sweepMode: "thrust", arcRadius: 1.25, arcHeight: 1.15, arcSpanDeg: 115, sideBias: -0.26 },
      burst: "zigzag",
      burstScale: 1.35,
      life: 0.24,
    },
    move: {
      trail: { bone: "socket_head_top", duration: 0.34, width: 0.34, style: 2, sweepMode: "dash", arcRadius: 1.35, arcHeight: 1.20, arcSpanDeg: 85, sideBias: 0 },
      burst: "zigzag",
      burstScale: 1.25,
      life: 0.24,
    },
    self: {
      trail: { bone: "socket_hand_r", duration: 0.42, width: 0.32, style: 2, sweepMode: "halo", arcRadius: 1.30, arcHeight: 1.25, arcSpanDeg: 320, sideBias: 0 },
      burst: "zigzag",
      burstScale: 1.60,
      life: 0.30,
    },
  },
  passive: {
    chargeScale: 0.95,
    arcStyle: 2,
    arcWidth: 0.20,
    arcJitter: 0.36,
  },
  cueId: "op_atk_volty",
};
