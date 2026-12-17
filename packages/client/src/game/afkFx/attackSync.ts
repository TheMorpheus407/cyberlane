// When AFK's attack clips strike (seconds into the clip); the clips are authored to
// these times and `packages/client/test/afkFx.test.ts` holds the two together.

/** The emitter arm is fully forward and fires in `attack_ranged`, `_2` and `_3`. */
export const AFK_RANGED_FIRE_MARKER = 0.2;
/** The swat lands in `attack_melee` and `attack_melee_2`. */
export const AFK_MELEE_HIT_MARKER = 0.25;
/** Lead before the release at which the wind-up starts: the arm cocks back behind his hood and whips forward. */
export const AFK_WINDUP_LEAD_RANGED = 0.17;
/** Lead before the hit: the arm rears up and comes down. */
export const AFK_WINDUP_LEAD_MELEE = 0.21;
