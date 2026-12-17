// Lane Drones defend their Operatives (when an enemy attacks an Operative, its Drones focus the attacker). An
// enemy Operative that damages an Operative draws the fire of that Operative's lane Drones around it for a
// while, the genre's call for help; towers do the same (structures.ts). Every hit renews the call. It ends early
// when the attacker leaves a Drone's leash or stops being a target the Drone may fight, and the Drone then marches
// on from where it is (drones.ts).
#include "sim/systems/droneAggro.h"
#include "sim/context.h"
#include "sim/systems/targeting.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"
#include "sim/world/spatial.h"

namespace cl::sim {

static base::Array<base::Ref<Entity>> found();

static base::Array<base::Ref<Entity>> found() {
  static thread_local const base::Array<base::Ref<Entity>> value = {};
  return value;
}

/**
 * A Drone fights what it can shoot from where it stands or walk at in a straight line. A unit behind a wall is
 * no target for it: walking at it would leave the Drone standing at the wall, and a way round would lead it off
 * its lane. A structure stands in its own footprint, and the Drone is in range before it reaches those cells.
 */
bool reachable(base::Ref<MatchContext> ctx, base::Ref<Entity> d, base::Ref<Entity> t) {
  return t->kind == EntityKind::structure || inAttackRange(d, t) || lineClear(ctx->grid, ctx->grid->free, d->x, d->y, t->x, t->y);
}

/**
 * `attacker` damaged `victim`, Operatives of two teams: the victim's lane Drones that have it within their
 * acquisition range (centre to edge) take the attacker for DRONE_AGGRO_SECONDS.
 */
void callForHelp(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> attacker, base::Ref<Entity> victim) {
  const double range = ctx->rules->drones->acquisition;
  const double reach = range + victim->radius;
  queryRadius(world->spatial, victim->x, victim->y, reach + 1, found());
  for (const auto& d : found()) {
    if (d->kind != EntityKind::drone || d->isSummon || d->lane < 0 || !d->alive || d->team != victim->team || distSq(d, victim) > reach * reach)
      continue;
    d->aggroId = attacker->id;
    d->aggroUntil = world->tick + base::round(DRONE_AGGRO_SECONDS * ctx->rules->tickRate);
  }
  found().setLength(0);
}

/**
 * The attacker a Drone answers a call for, while the call lasts and the attacker is a target the Drone may fight
 * within `leash` metres (edge); otherwise the call is over and the result undefined.
 */
base::Opt<base::Ref<Entity>> calledTarget(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> d, double leash) {
  if (d->aggroId == 0) return base::none;
  const base::Opt<base::Ref<Entity>> t = world->tick < d->aggroUntil ? getEntity(world, d->aggroId) : base::none;
  const double reach = leash + (t ? t->radius : 0);
  if (t && isEnemyTarget(d, *t) && distSq(d, *t) <= reach * reach && reachable(ctx, d, *t)) return t;
  d->aggroId = 0;
  return base::none;
}

}  // namespace cl::sim
