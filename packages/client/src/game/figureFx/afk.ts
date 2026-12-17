// AFK in the generic effect tables: his muzzle sockets, the look of his shot, his sound cue. The strokes of his
// gestures are drawn by his own kit (`afkFx/`), so this profile has no trail specs.
import type { FigureFxProfile } from "./types.ts";

export const AFK_FX: FigureFxProfile = {
  id: "afk",
  // Brick-red / keycap-white accent from docs/characters/afk.md.
  accentHex: 0xf08c7a,
  muzzle: {
    bone: "socket_muzzle",
    localOffset: [0, 0, 0],
    secondaryBone: "socket_screen",
  },
  muzzleBurst: {
    kind: "reticle",
    scale: 1.22,
    life: 0.20,
    secondaryBurst: "reticle",
  },
  shot: {
    styleId: 6,
    length: 1.85,
    width: 0.40,
    wakeLength: 2.0,
    wakeWidth: 0.12,
  },
  impact: {
    kind: "reticle",
    scale: 1.08,
    life: 0.24,
    ring: false,
  },
  casts: {
    line: {
      burst: "reticle",
      burstScale: 1.45,
      life: 0.26,
    },
    cone: {
      burst: "reticle",
      burstScale: 1.40,
      life: 0.28,
    },
    circle: {
      burst: "reticle",
      burstScale: 1.38,
      life: 0.26,
    },
    target: {
      burst: "reticle",
      burstScale: 1.35,
      life: 0.24,
    },
    move: {
      burst: "reticle",
      burstScale: 1.20,
      life: 0.22,
    },
    self: {
      burst: "reticle",
      burstScale: 1.55,
      life: 0.30,
    },
  },
  passive: {
    chargeScale: 0.88,
    arcStyle: 3,
    arcWidth: 0.16,
    arcJitter: 0.26,
  },
  cueId: "op_atk_afk",
};
