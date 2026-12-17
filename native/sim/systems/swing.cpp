// When an Operative's basic attack starts (the rule: a started attack goes through). Range decides
// whether an attack starts; a started attack is released when the attack is ready, wherever its target has gone
// by then, and the Operative stands for it instead of following (orders.ts). It starts ATTACK_WINDUP_TICKS
// before the attack is ready, or at once if the attack is ready already, so the cadence stays as it was.
#include "sim/systems/swing.h"

#include "sim/systems/targeting.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

/**
 * The target of the Operative's started attack, if it has one. A started attack belongs to the attack order it
 * was started under (a new order or another target ends it unreleased) and lasts while its target can be
 * attacked; range and sight do not end it.
 */
base::Opt<base::Ref<Entity>> swingOf(base::Ref<World> world, base::Ref<Entity> e) {
  if (e->swingTarget == 0) return base::none;
  const auto t = e->order == ORDER_ATTACK && e->targetId == e->swingTarget ? getEntity(world, e->swingTarget) : base::none;
  if (t && isAttackable(*t)) return t;
  e->swingTarget = 0;
  return base::none;
}

/**
 * True if the Operative releases its attack at its order's target this tick. Starts the attack when it may: an
 * attack order, the target in range, at most ATTACK_WINDUP_TICKS before the attack is ready. Being kept from
 * attacking (`blocked`: stunned, disarmed, its own Program wind-up, pushed) ends a started attack unreleased.
 */
bool swingReleases(base::Ref<World> world, base::Ref<Entity> e, bool blocked) {
  const auto started = swingOf(world, e);
  if (blocked) {
    e->swingTarget = 0;
    return false;
  }
  if (!started) {
    if (e->order != ORDER_ATTACK || world->tick < e->atkReadyTick - ATTACK_WINDUP_TICKS) return false;
    const auto t = getEntity(world, e->targetId);
    if (!t || !isAttackable(*t) || !inAttackRange(e, *t)) return false;
    e->swingTarget = t->id;
  }
  if (world->tick < e->atkReadyTick) return false;
  e->swingTarget = 0;
  return true;
}

}  // namespace cl::sim
