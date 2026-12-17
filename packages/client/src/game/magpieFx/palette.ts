// MAGPIE's effect colours and the names of her own mesh pools (`docs/characters/magpie.md`: rust orange and
// verdigris green with black; saw teeth and triangles, everything slightly crooked).

/** The rust orange of DOLORES's plates and her boiler suit. */
export const RUST = 0xf0692a;
/** Verdigris green of DOLORES's second plate colour. */
export const VERDIGRIS = 0x4fb891;
/** The white-yellow of a welding arc; small on purpose. */
export const WELD_WHITE = 0xfff1cf;
/** Welding sparks on their way down. */
export const SPARK_YELLOW = 0xffc23a;
/** Bare scrap steel catching light. */
export const STEEL = 0xcfd6dc;

/** Pools MAGPIE's kit brings (declared in `magpieKit.ts`, drawn with the shaders of `scrapShader.ts` and `groundShader.ts`). */
export const POOL = {
  /** A band with saw teeth on its outer edge, open (the trail of DOLORES). */
  saw: "magpie.saw",
  /** A closed toothed ring: a gear. */
  gear: "magpie.gear",
  /** Half a ring with long teeth on the inside: one jaw of a trap. */
  jaw: "magpie.jaw",
  /** A crooked triangular scrap plate standing along +Z. */
  shard: "magpie.shard",
  /** A ground plane for cracked pavement, gouges and stamped marks. */
  ground: "magpie.ground",
} as const;

/** `uParam.w` of the scrap shader. */
export const SCRAP = {
  /** Wipes in from tail to tip, then crumbles away in chips, the tail first. */
  swing: 0,
  /** Present at once, crumbles at the end. */
  ring: 1,
  /** A plate: `u` runs from its foot to its tip. */
  plate: 2,
} as const;

/** `uParam.y` of the ground shader. */
export const GROUND = {
  /** Cracked crater with a saw-toothed rim on the exact radius. */
  crater: 0,
  /** A fissure along the plane's z axis between two exact edges. */
  fissure: 1,
  /** Gouges across a sector of half angle `uExtra.x`. */
  gouge: 2,
  /** A gear whose teeth light up clockwise with `uExtra.x` (progress); `uExtra.y` lock-in, `uExtra.z` enemy. */
  gearClock: 3,
  /** A hex nut stamped on the road, with glints. */
  nut: 4,
  /** A gear breaking apart, dark, open in the middle. */
  wreck: 5,
  /** Teeth on the exact radius pointing inward, marching: a warning before something lands. */
  warn: 6,
} as const;
