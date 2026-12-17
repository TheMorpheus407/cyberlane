// Pure timing helpers that fit SUDO's basic-attack animation, whip trail, and predicted
// projectile launch/arrival to the server's authoritative hit tick in render-clock time.

/** Lead time (seconds) before release for SUDO's ranged whip wind-up coil. */
export const SUDO_WINDUP_LEAD_RANGED = 0.175;
/** Lead time (seconds) before impact for SUDO's melee whip wind-up coil (matches her physical 0.20 s slash snap). */
export const SUDO_WINDUP_LEAD_MELEE = 0.200;
/** Lead time (seconds) before release/strike when SUDO's forward whip crescent trail begins recording. */
export const SUDO_TRAIL_LEAD = 0.085;
/** Physical forward-snap peak time (seconds) inside SUDO's `attack_melee` and `attack_melee_2` clips. */
export const SUDO_MELEE_SNAP_MARKER = 0.20;
/** Lead time (seconds) before release for LUX's ranged flourish (her `fire` marker: the Applicator reaches its point). */
export const LUX_RANGED_WINDUP_LEAD = 0.200;
/** Lead time (seconds) before impact for LUX's melee slash wind-up (matches her physical 0.22 s slash peak). */
export const LUX_MELEE_WINDUP_LEAD = 0.220;
/** Lead time (seconds) before impact when LUX's live hand-anchored melee slash trail begins recording. */
export const LUX_MELEE_TRAIL_LEAD = 0.105;
/** Physical forward-strike peak time (seconds) inside LUX's `attack_melee` and `attack_melee_2` clips. */
export const LUX_MELEE_HIT_MARKER = 0.220;
/** Release tolerance (seconds) so frame quantization lands on the target render tick without overshooting by a frame. */
export const SUDO_RELEASE_EPS = 0.008;

/**
 * Exact server basic-projectile travel ticks from `fireAttacks` to `moveProjectiles` impact
 * (`packages/sim/src/systems/step.ts` runs `moveProjectiles` before `fireAttacks`).
 */
export function basicAttackTravelTicks(
  distance: number,
  targetRadius: number,
  projSpeed: number,
  tickRate: number,
): number {
  const stepPerTick = projSpeed / Math.max(1, tickRate);
  if (stepPerTick <= 0) return 1;
  return Math.max(1, Math.ceil(Math.max(0, distance - targetRadius) / stepPerTick));
}

export interface SudoFlightTimingInput {
  melee: boolean;
  firedTick: number;
  launchTick: number | null;
  hitTick: number | null;
  autoRepeat: boolean;
  windowTicks: number;
  travelTicks: number;
  /** Exact server-reported integer cooldown completion tick (`view.tick + view.self.attackReadyIn`), if known. */
  serverReadyTick?: number | null;
}

/**
 * Target render tick at which SUDO's strike/release marker should land:
 * - Melee: lands on the server's damage tick (`hitTick`), so the physical tail slash peak coincides
 *   with the target flash and damage number.
 * - Ranged: lands on the server's launch tick (`launchTick`), so the projectile spawns at the tail
 *   snap and travels for the exact server flight duration to arrive on `hitTick`.
 */
export function sudoTargetRenderTick(input: SudoFlightTimingInput): number {
  let estLaunch: number;
  if (input.launchTick !== null) {
    estLaunch = input.launchTick;
  } else if (input.autoRepeat) {
    const srv = input.serverReadyTick;
    estLaunch = srv !== undefined && srv !== null && Math.abs(srv - input.firedTick) <= 3
      ? srv
      : Math.floor(input.firedTick);
  } else {
    const w = Math.max(1, input.windowTicks);
    estLaunch = Math.ceil(input.firedTick / w) * w;
  }
  if (input.melee) {
    return input.hitTick ?? (estLaunch + input.travelTicks);
  }
  return estLaunch;
}

/** Foreseen render tick for SUDO's next repeated basic attack before `AttackFlights.update` spawns the flight. */
export function sudoPrepRenderTick(nextReadyTick: number, melee: boolean, travelTicks: number): number {
  return melee ? nextReadyTick + travelTicks : nextReadyTick;
}
