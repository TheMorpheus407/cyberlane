// What a Program cast looks like to its effect: where it starts, where it aims, its area, when it releases.

export interface CastShape {
  unitId: number;
  /** Caster on the ground. */
  ox: number;
  oy: number;
  /** Aim point on the ground. */
  ax: number;
  ay: number;
  /** Unit vector from the caster to the aim point, and its yaw for a mesh whose +Z runs along it. */
  ux: number;
  uy: number;
  yaw: number;
  /** Tail tip (the muzzle) at the key press: ground x, height, ground y. */
  mx: number;
  mh: number;
  my: number;
  radius: number;
  angleDeg: number;
  length: number;
  width: number;
  /** Seconds from the key press to the release. */
  windup: number;
  teamHex: number;
}
