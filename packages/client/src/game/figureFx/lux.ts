// LUX in the generic effect tables: her muzzle sockets, the look of her dart, her sound cue. The strokes of her
// gestures are drawn by her own kit (`luxFx/`), so this profile has no trail specs.
import type { FigureFxProfile } from "./types.ts";

export const LUX_FX: FigureFxProfile = {
  id: "lux",
  // Champagne gold accent from docs/characters/lux.md.
  accentHex: 0xf5d996,
  muzzle: {
    bone: "socket_hand_r",
    localOffset: [0, 0, 0],
    secondaryBone: "socket_shoulder_l",
  },
  muzzleBurst: {
    kind: "ringFlash",
    scale: 1.32,
    life: 0.22,
    secondaryBurst: "ringFlash",
  },
  shot: {
    styleId: 2,
    length: 1.85,
    width: 0.40,
    wakeLength: 2.0,
    wakeWidth: 0.13,
  },
  impact: {
    kind: "ringFlash",
    scale: 1.05,
    life: 0.24,
    ring: true,
  },
  casts: {
    line: {
      burst: "ringFlash",
      burstScale: 1.45,
      life: 0.26,
    },
    cone: {
      burst: "ringFlash",
      burstScale: 1.40,
      life: 0.26,
    },
    circle: {
      burst: "ringFlash",
      burstScale: 1.35,
      life: 0.26,
    },
    target: {
      burst: "ringFlash",
      burstScale: 1.48,
      life: 0.28,
    },
    move: {
      burst: "ringFlash",
      burstScale: 1.15,
      life: 0.22,
    },
    self: {
      burst: "ringFlash",
      burstScale: 1.38,
      life: 0.26,
    },
  },
  passive: {
    chargeScale: 0.85,
    arcStyle: 0,
    arcWidth: 0.15,
    arcJitter: 0.20,
  },
  cueId: "op_atk_lux",
};
