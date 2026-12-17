// AFK's colours and constants for his effects (`docs/characters/afk.md`: heather grey and brick red, with black;
// shapes are right angles: keycaps, brackets, pixel grids, dotted lines).

/** Hot brick red, his second colour beside the team colour. */
export const AFK_BRICK = 0xff5a3c;
/** Keycap legend white with a hint of the heather grey. */
export const AFK_KEY_WHITE = 0xf2ece4;

/** Pools AFK's kit brings along. */
export const PLATES = "afkPlates";
export const PIXELS = "afkPixels";
export const RAILS = "afkRails";
export const KEYCAPS = "afkKeycaps";

/** Tilt (about X) that turns a plate's face toward the match camera (pitch 52 degrees). */
export const FACE_CAMERA_RX = 0.66;

/** `p1` of a plate in `PLATES`. */
export const PlateMode = { Brackets: 0, SquareRing: 1, Progress: 2 } as const;
/** `p1` of a plate in `PIXELS`. */
export const PixelMode = { Grid: 0, Emote: 1 } as const;
/** Glyph of an emote plate (`ex0`): what his chest display would show. */
export const Emote = { Smile: 0, Dead: 1, Alert: 2, Play: 3 } as const;
/** `p1` of a rail: dashes or a solid line with running pulses. */
export const RailMode = { Dotted: 0, Solid: 1 } as const;

export interface Aim {
  ux: number;
  uy: number;
  /** Unit vector to the right of the aim. */
  nx: number;
  ny: number;
  yaw: number;
}

export function aimOf(dx: number, dy: number): Aim {
  const l = Math.hypot(dx, dy) || 1;
  const ux = dx / l;
  const uy = dy / l;
  return { ux, uy, nx: uy, ny: -ux, yaw: Math.atan2(ux, uy) };
}

/** Yaw and pitch (for a mesh whose +Z runs along the line, rotation order YXZ) and length of a line between two points. */
export function lineBetween(ax: number, ay: number, az: number, bx: number, by: number, bz: number): { ry: number; rx: number; length: number } {
  const dx = bx - ax;
  const dy = by - ay;
  const dz = bz - az;
  const flat = Math.hypot(dx, dz);
  return { ry: Math.atan2(dx, dz), rx: -Math.atan2(dy, flat), length: Math.hypot(flat, dy) };
}
