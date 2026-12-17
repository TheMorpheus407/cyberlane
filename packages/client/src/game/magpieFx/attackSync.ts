// Where in MAGPIE's attack clips DOLORES lets go or lands, and how early her wind-up starts, so the clip's strike
// falls on the server's launch (ranged) or hit (melee) tick. Pure numbers; `basicAttackSync.ts` holds her entry.

/** Seconds into `attack_ranged`, `_2`, `_3` at which DOLORES is furthest forward and the scrap bolt leaves. */
export const MAGPIE_RANGED_FIRE_MARKER = 0.2;
/** Seconds into `attack_melee` and `attack_melee_2` at which the punch lands. */
export const MAGPIE_MELEE_HIT_MARKER = 0.25;
/** The wind-up starts this long before the release: the whole drag back of the arm is seen. */
export const MAGPIE_WINDUP_LEAD_RANGED = 0.2;
export const MAGPIE_WINDUP_LEAD_MELEE = 0.25;
/** The arc at her knuckles and the trail behind the fist start this long before the release. */
export const MAGPIE_TRAIL_LEAD = 0.1;
/** Release tolerance (seconds) so frame quantisation lands on the target render tick without overshooting by a frame. */
export const MAGPIE_RELEASE_EPS = 0.008;
