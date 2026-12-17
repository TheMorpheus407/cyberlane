// Where MVP's basic attacks strike inside their clips, for `basicAttackSync.ts` (no three.js, no DOM).
// The values are measured on her clips with `scripts/measureSudoSync.ts` (`SYNC_FIGURE=mvp`); when her clips are
// rebuilt, measure again and change them here.

/** The gear leaves the emitter at this time (seconds) of `attack_ranged`, `attack_ranged_2` and `attack_ranged_3`. */
export const MVP_RANGED_FIRE_MARKER = 0.2;
/** The pirouette's leading plate passes the target at this time (seconds) of `attack_melee` and `attack_melee_2`. */
export const MVP_MELEE_HIT_MARKER = 0.25;
/** The arabesque begins this long before the release. */
export const MVP_WINDUP_LEAD_RANGED = 0.175;
/** The pirouette begins this long before the hit: its whole first quarter turn. */
export const MVP_WINDUP_LEAD_MELEE = 0.25;
/** Release tolerance (seconds), so that frame quantisation lands on the target render tick and not one frame late. */
export const MVP_RELEASE_EPS = 0.008;
