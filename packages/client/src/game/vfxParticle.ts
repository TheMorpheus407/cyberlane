export const Shape = {
  Ring: 0,
  Burst: 1,
  Shards: 2,
  Hex: 3,
  Arcs: 4,
  Chevron: 5,
  Streak: 6,
  Column: 7,
  Diamond: 8,
  Disc: 9,
  Flash: 10,
  Splinters: 11,
  GearFlakes: 12,
  FigureBurst: 13,
  ChargeGlow: 14,
  Smoke: 16,
  Glow: 17,
  Pressure: 18,
} as const;
export type Shape = (typeof Shape)[keyof typeof Shape];
/** Ground: flat on the floor. Billboard: turned to the camera. Along: a ribbon along a direction, its width facing the camera. */
export const Axes = { Ground: 0, Billboard: 1, Along: 2 } as const;
type Axes = (typeof Axes)[keyof typeof Axes];

export interface Particle {
  shape: Shape;
  axes: Axes;
  x: number;
  h: number;
  y: number;
  /** Rise per second (metres). */
  vh: number;
  size: number;
  /** Size at the end of the life, as a factor. */
  grow: number;
  /** Height for billboards and columns (metres); 0 = square. */
  tall: number;
  rot: number;
  dx: number;
  dy: number;
  color: number;
  alpha: number;
  born: number;
  hold?: number;
  realStart?: number;
  life: number;
  seed: number;
  extra: number;
  /** Seconds before it appears (staggered rings). */
  delay: number;
}
