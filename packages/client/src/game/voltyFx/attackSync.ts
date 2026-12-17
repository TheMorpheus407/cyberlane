// The times inside VOLTY's basic-attack clips that the client fits to the server's ticks
// (the clips are authored to them; `basicAttackSync.ts` uses them).

/** The shot leaves on this time of `attack_ranged`, `_2` and `_3`: the top of the can's jab, in the air. */
export const VOLTY_RANGED_FIRE_MARKER = 0.24;
/** The hit lands on this time of `attack_melee` (belly at its furthest) and `attack_melee_2` (can down on the target). */
export const VOLTY_MELEE_HIT_MARKER = 0.26;
/**
 * Wind-up before the release (the squash and the pop) and before the hit (rearing back, then the lunge): the
 * longest lead the clip director pre-coils (`PREP_MAX_LEAD` in figureAnim.ts), so the clips play close to their
 * own speed.
 */
export const VOLTY_WINDUP_LEAD_RANGED = 0.22;
export const VOLTY_WINDUP_LEAD_MELEE = 0.22;
/** Release tolerance (seconds) so frame quantization lands on the target render tick without overshooting by a frame. */
export const VOLTY_RELEASE_EPS = 0.008;
