// Pure timing helpers fitting OMA's basic attacks (ranged + melee) and Program casts
// (W cone, E circle, R target, D dash, F self) to the server's authoritative hit/launch
// ticks in render-clock time (zero three.js, zero DOM).

/** Physical release peak (seconds) inside OMA's `attack_ranged`, `attack_ranged_2`, and `attack_ranged_3`. */
export const OMA_RANGED_FIRE_MARKER = 0.20;
/** Physical downward-whack impact peak (seconds) inside OMA's `attack_melee` and `attack_melee_2`. */
export const OMA_MELEE_HIT_MARKER = 0.22;
/** Wind-up lead (seconds) before release for OMA's ranged fencing thrust. */
export const OMA_WINDUP_LEAD_RANGED = 0.175;
/** Wind-up lead (seconds) before impact for OMA's melee diagonal cane whack. */
export const OMA_WINDUP_LEAD_MELEE = 0.22;
/** Lead time (seconds) before impact when OMA's melee slash ribbon starts sweeping down with the cane. */
export const OMA_MELEE_TRAIL_LEAD = 0.085;
/** Release tolerance (seconds) so 60 FPS frame quantization lands on the target render tick without overshooting. */
export const OMA_RELEASE_EPS = 0.008;

export interface OmaCastTimingInput {
  /** Prediction clock (`est`) when `sendCast()` ran. */
  sentEstTick: number;
  /** Authoritative server command application tick from `ack` or `cast` event, once known. */
  appliesTick: number | null;
  /** Authoritative server damage event tick for this cast (arrives 4.5 ticks before renderTick reaches it). */
  damageTick: number | null;
  /** Server wind-up duration in ticks (`Math.max(1, Math.round(castSeconds * tickRate))`). */
  windupTicks: number;
  /** Command window size in ticks. */
  windowTicks: number;
}

/** True for OMA non-projectile casts whose animation strike, VFX burst, and server hit sync on `renderTick`. */
export function omaIsRenderSyncedCast(shapeKind: string, isDirectStrike: boolean): boolean {
  if (isDirectStrike) return true;
  return shapeKind === "circle" || shapeKind === "cone" || shapeKind === "target" || shapeKind === "self" || shapeKind === "nova";
}

/**
 * Authoritative render tick on which OMA's cast strike/stamp/mark and main visual burst should land:
 * - Once the server's `damage` event arrives (still 150 ms ahead of `renderTick`), locks onto exact `damageTick`.
 * - Before that, uses `appliesTick + windupTicks` (from `ack` / `cast`), or `ceil(sentEstTick / windowTicks) * windowTicks + windupTicks`.
 */
export function omaCastTargetRenderTick(input: OmaCastTimingInput): number {
  if (input.damageTick !== null) return input.damageTick;
  const w = Math.max(1, input.windowTicks);
  const castStart = input.appliesTick ?? Math.ceil(input.sentEstTick / w) * w;
  const windup = Math.max(0, input.windupTicks);
  // Programs with wind-up emit their effect on the tick after wind-up finishes (matches castPredict.ts).
  return castStart + windup + (windup > 0 ? 1 : 0);
}

/**
 * Render tick on which OMA's `D` dash (`mob.dash`) begins high-speed travel on screen, so her crouch-coil
 * anticipation holds smoothly right into launch with zero motionless idle frames.
 */
export function omaDashLaunchRenderTick(
  sentEstTick: number,
  appliesTick: number | null,
  windupTicks: number,
  windowTicks: number,
): number {
  const w = Math.max(1, windowTicks);
  const castStart = appliesTick ?? Math.ceil(sentEstTick / w) * w;
  return castStart + Math.max(0, windupTicks);
}
