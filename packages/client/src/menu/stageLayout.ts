// Pure framing and selection math for the Operative stage close views (shop, room picker, match result).
// Kept free of DOM and WebGL so the pad projection and camera framing are unit-tested directly.

import { STAGE_POSES } from "./stagePoses.ts";

export type StageSurface = "shop" | "room" | "result";
export type StageMode = "3d" | "art";

/** Natural dimensions of art/ui/gen/deck.webp and the standing point on its glowing circular pad. */
export const DECK_WIDTH = 1920;
export const DECK_HEIGHT = 1080;
export const DECK_PAD_U = 0.205;
export const DECK_PAD_V = 0.690;

export interface StageFrame {
  /** CSS object-position percentages (0..100) for the deck.webp backdrop. */
  objectPosX: number;
  objectPosY: number;
  /** Normalized screen coordinates (0..1, origin top-left) where the figure's feet meet the deck pad. */
  footX: number;
  footY: number;
  /** Normalized screen height fraction occupied by the figure from feet to crown. */
  heightFrac: number;
  /** Perspective camera vertical field of view in degrees. */
  fovDeg: number;
  /** Camera orbit distance in metres. */
  distance: number;
  /** World-space Y looked at by the camera (metres above feet). */
  targetY: number;
  /** World-space camera height (metres above feet). */
  cameraY: number;
  /** Horizontal lens shift passed to PerspectiveCamera.setViewOffset (CSS pixels). */
  viewOffsetX: number;
  /** Default camera yaw around the figure in radians (positive orbits to the figure's left/+X side). */
  yawRad: number;
}

function clamp(v: number, lo: number, hi: number): number {
  return v < lo ? lo : v > hi ? hi : v;
}

/** Infers which close-view surface hosts `stageElement` from its container class name. */
export function stageSurfaceOf(classes: { contains(token: string): boolean }): StageSurface {
  if (classes.contains("result-stage")) return "result";
  if (classes.contains("figure-scene")) return "room";
  return "shop";
}

/** Chooses live 3D close-LOD rendering vs the static stage painting; stays on stage image while `enable3d` is off. */
export function stageMode(_surface: StageSurface, hasCloseModel: boolean, enable3d = false): StageMode {
  if (!enable3d || !hasCloseModel) return "art";
  return "3d";
}

/**
 * Computes exact backdrop positioning and tilt-shift camera framing so a 3D figure of `figureHeight` metres stands
 * squarely on the glowing circular deck pad of `deck.webp` across portrait shop cards, room cards and 16:9 results.
 */
export function stageFrame(surface: StageSurface, width: number, height: number, figureHeight: number, figureId?: string): StageFrame {
  const w = Math.max(1, width);
  const h = Math.max(1, height);
  const figH = Math.max(0.8, figureHeight);

  const scale = Math.max(w / DECK_WIDTH, h / DECK_HEIGHT);
  const dispW = DECK_WIDTH * scale;
  const dispH = DECK_HEIGHT * scale;

  const wantFootX = surface === "result" ? 0.215 : 0.5;
  let posX = 0.5;
  if (dispW > w + 0.5) {
    posX = clamp((w * wantFootX - DECK_PAD_U * dispW) / (w - dispW), 0, 1);
  }
  const posY = surface === "shop" ? 0.36 : 0.5;

  const offsetX = (w - dispW) * posX;
  const offsetY = (h - dispH) * posY;
  const footX = clamp((offsetX + DECK_PAD_U * dispW) / w, 0.12, 0.88);
  const footY = clamp((offsetY + DECK_PAD_V * dispH) / h, 0.52, 0.84);

  const heightScale = clamp(0.95 + (figH - 1.7) * 0.12, 0.90, 1.04);
  const baseFrac = surface === "result" ? 0.62 : surface === "room" ? 0.59 : 0.60;
  const maxFrac = Math.max(0.32, footY - 0.085);
  const heightFrac = Math.min(baseFrac * heightScale, maxFrac);

  const fovDeg = 26;
  const spanY = figH / heightFrac;
  const distance = spanY / (2 * Math.tan((fovDeg * Math.PI) / 360));
  const targetY = (figH * (footY - 0.5)) / heightFrac;
  const cameraY = targetY + figH * 0.04;
  const viewOffsetX = (0.5 - footX) * w;
  const yawRad = (figureId ? STAGE_POSES[figureId]?.yawRad : undefined) ?? -0.14;

  return {
    objectPosX: posX * 100,
    objectPosY: posY * 100,
    footX,
    footY,
    heightFrac,
    fovDeg,
    distance,
    targetY,
    cameraY,
    viewOffsetX,
    yawRad,
  };
}
