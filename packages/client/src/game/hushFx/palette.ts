// HUSH's colours and the shader modes of his three shapes (`docs/characters/hush.md`: oxblood and bone white with
// black; warm candle light is his glow). Pure data, no three.js.

/** Bone white of his stole and plating. */
export const HUSH_BONE = 0xede6d8;
/** Candle light: the warm glow of everything he lights. */
export const HUSH_CANDLE = 0xffb85c;
/** Oxblood of his coat, raised far enough to read as light on a dark road. */
export const HUSH_OXBLOOD = 0xa3202f;

/** `p1` of the `slabs`, `panels`, `leaves` and `chips` pools (`slabShader.ts`). */
export const SLAB = {
  /** Solid dark stone with a bone edge and a team inlay line. */
  monolith: 0,
  /** Only the edge and an inner line: a seal, a lock, a gate. */
  frame: 1,
  /** The confessional grille: a lattice of lit square openings between dark bars. */
  grille: 2,
  /** A bronze door leaf with two sunk panels. */
  door: 3,
  /** A ribbon of rectangular steps rising toward its head. */
  steps: 4,
  /** A soft wall of candle light, bright at the foot. */
  light: 5,
} as const;

/** `p1` of the `plates` pool (`groundShader.ts`). */
export const PLATE = {
  /** A stamped rectangular seal. */
  stamp: 0,
  /** Cracks that run along a square lattice from the middle. */
  crack: 1,
  /** A round area at its exact radius with the grille inside. */
  circle: 2,
  /** A cone's sector with stepped thresholds. */
  sector: 3,
  /** A line's lane with slabs moving along it. */
  lane: 4,
  /** A plaque with five candle pictograms that light or go out. */
  plaque: 5,
} as const;

/** `p1` of the `flames` pool (`flameShader.ts`). */
export const FLAME = {
  bare: 0,
  /** The sponsor's pictogram: the flame in a box. */
  boxed: 1,
} as const;
