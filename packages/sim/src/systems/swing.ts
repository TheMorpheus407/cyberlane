// When an Operative's basic attack starts (the rule: a started attack goes through). Range decides
// whether an attack starts; a started attack is released when the attack is ready, wherever its target has gone
// by then, and the Operative stands for it instead of following (orders.ts). It starts ATTACK_WINDUP_TICKS
// before the attack is ready, or at once if the attack is ready already, so the cadence stays as it was.
import type { Entity, World } from "../types.ts";
import { ORDER_ATTACK } from "../types.ts";
import { getEntity, inAttackRange } from "../world/entity.ts";
import { isAttackable } from "./targeting.ts";

/** Ticks from the start of an Operative's basic attack to its release; the client's wind-up plays inside them. */
export const ATTACK_WINDUP_TICKS = 7;

/**
 * The target of the Operative's started attack, if it has one. A started attack belongs to the attack order it
 * was started under (a new order or another target ends it unreleased) and lasts while its target can be
 * attacked; range and sight do not end it.
 */
export function swingOf(world: World, e: Entity): Entity | undefined {
  if (e.swingTarget === 0) return undefined;
  const t = e.order === ORDER_ATTACK && e.targetId === e.swingTarget ? getEntity(world, e.swingTarget) : undefined;
  if (t && isAttackable(t)) return t;
  e.swingTarget = 0;
  return undefined;
}

/**
 * True if the Operative releases its attack at its order's target this tick. Starts the attack when it may: an
 * attack order, the target in range, at most ATTACK_WINDUP_TICKS before the attack is ready. Being kept from
 * attacking (`blocked`: stunned, disarmed, its own Program wind-up, pushed) ends a started attack unreleased.
 */
export function swingReleases(world: World, e: Entity, blocked: boolean): boolean {
  const started = swingOf(world, e);
  if (blocked) {
    e.swingTarget = 0;
    return false;
  }
  if (!started) {
    if (e.order !== ORDER_ATTACK || world.tick < e.atkReadyTick - ATTACK_WINDUP_TICKS) return false;
    const t = getEntity(world, e.targetId);
    if (!t || !isAttackable(t) || !inAttackRange(e, t)) return false;
    e.swingTarget = t.id;
  }
  if (world.tick < e.atkReadyTick) return false;
  e.swingTarget = 0;
  return true;
}
