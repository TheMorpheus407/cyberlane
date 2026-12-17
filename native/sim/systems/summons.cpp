// Autonomous summon control (Wave 7): turrets (stationary attackers), pets (follow + attack), clones (illusions),
// and decoys (expiry + onDeath burst).
#include "sim/systems/summons.h"

#include "sim/programs/api.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/systems/movement.h"
#include "sim/systems/targeting.h"
#include "sim/world/entity.h"
#include "sim/world/spatial.h"

namespace cl::sim {

static base::Opt<base::Ref<Entity>> nearestEnemy(base::Ref<World> world, base::Ref<Entity> e, double range);

constexpr double ACQUIRE_RANGE = 8;
constexpr double FOLLOW_LEASH = 6;

static base::Opt<base::Ref<Entity>> nearestEnemy(base::Ref<World> world, base::Ref<Entity> e, double range) {
  const auto found = queryRadius(world->spatial, e->x, e->y, range + MAX_UNIT_RADIUS, world->queryScratch);
  base::Opt<base::Ref<Entity>> best = base::none;
  double bestD2 = base::Infinity;
  for (double i = 0; i < found.length(); i++) {
    const auto t = found[i];
    if (!isEnemyTarget(e, t)) continue;
    const double reach = range + t->radius;
    const double d2 = distSq(e, t);
    if (d2 > reach * reach) continue;
    if (d2 < bestD2 || (d2 == bestD2 && best != base::none && t->id < best->id)) {
      best = t;
      bestD2 = d2;
    }
  }
  return best;
}

/** Updates every live Program summon (turret, pet, clone, decoy) once per tick. */
void updateSummons(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto list = world->entities;
  const auto rt = base::make<Rt>({.ctx = ctx, .world = world});
  for (double i = 0; i < list.length(); i++) {
    const auto e = list[i];
    if (!e->isSummon || !e->alive || e->removed || e->obj == base::none || !e->obj->is<SummonObject>()) continue;
    const auto obj = e->obj->as<SummonObject>();
    if (world->tick >= obj->until) {
      if (obj->role == SummonObjectRole::decoy || obj->role == SummonObjectRole::clone) {
        const auto node = obj->exec->prog->nodes[obj->node];
        const auto c = childCtx(obj->c);
        c->x = e->x;
        c->y = e->y;
        c->targetId = 0;
        run(rt, obj->exec, node, "onDeath", c);
      }
      e->alive = false;
      e->removed = true;
      continue;
    }
    if (obj->role == SummonObjectRole::decoy) continue;
    const auto owner = getEntity(world, e->srcId);
    if (obj->role == SummonObjectRole::turret) {
      auto t = getEntity(world, e->targetId);
      if (!t || !isEnemyTarget(e, *t) || !inAttackRange(e, *t)) t = nearestEnemy(world, e, e->atkRange);
      e->targetId = t ? t->id : 0;
      continue;
    }
    // Mobile combat summons (pet, clone): prefer owner's current enemy target if close, else nearest enemy.
    base::Opt<base::Ref<Entity>> t = base::none;
    if (owner && owner->alive && owner->targetId != 0) {
      const auto ot = getEntity(world, owner->targetId);
      if (ot && isEnemyTarget(e, *ot) && distSq(e, *ot) <= (ACQUIRE_RANGE + 2) * (ACQUIRE_RANGE + 2)) t = ot;
    }
    if (!t) {
      const auto cur = getEntity(world, e->targetId);
      if (cur && isEnemyTarget(e, *cur) && distSq(e, *cur) <= (ACQUIRE_RANGE + 2) * (ACQUIRE_RANGE + 2))
        t = cur;
      else
        t = nearestEnemy(world, e, ACQUIRE_RANGE);
    }
    e->targetId = t ? t->id : 0;
    if (t) {
      if (inAttackRange(e, *t))
        stopMoving(e);
      else
        steerTo(e, t->x, t->y);
    } else if (owner && owner->alive) {
      if (distSq(e, *owner) > FOLLOW_LEASH * FOLLOW_LEASH)
        steerTo(e, owner->x, owner->y);
      else if (distSq(e, *owner) < 2.2 * 2.2)
        stopMoving(e);
    }
  }
}

}  // namespace cl::sim
