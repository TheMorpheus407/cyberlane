// Timing constants that bind HUSH's basic attacks to the server's ticks in render-clock time (no three.js, no DOM).
// His clips are authored to these (FIRE, HIT).

/** The piston is furthest forward at this time (seconds) in `attack_ranged`, `attack_ranged_2` and `attack_ranged_3`. */
export const HUSH_RANGED_FIRE_MARKER = 0.20;
/** The hammer is lowest in front of him at this time (seconds) in `attack_melee` and `attack_melee_2`. */
export const HUSH_MELEE_HIT_MARKER = 0.25;
/** The clip starts this long before the launch tick, so the piston's full extension is the launch. */
export const HUSH_WINDUP_LEAD_RANGED = HUSH_RANGED_FIRE_MARKER;
/** The clip starts this long before the damage tick, so the hammer lands on the damage. */
export const HUSH_WINDUP_LEAD_MELEE = HUSH_MELEE_HIT_MARKER;
/** The hand's trail starts when the forearm comes over the top: the last tenth of a second of the blow. */
export const HUSH_MELEE_TRAIL_LEAD = 0.10;
/** Release tolerance (seconds) so frame quantisation lands on the target render tick without overshooting by a frame. */
export const HUSH_RELEASE_EPS = 0.008;
