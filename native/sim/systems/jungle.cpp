// Jungle: camps of neutrals that stand, hit back, pay Credits and return after a while, and the neutral Wrecker,
// which behaves like a camp of one with its own target rule. What the camps' buffs, the Relay and the Wrecker do
// is in systems/objectives.ts (M5).
#include "sim/systems/jungle.h"
#include "sim/programs/derive.h"
#include "sim/programs/status.h"
#include "sim/programs/statusHooks.h"
#include "sim/systems/movement.h"
#include "sim/systems/objectives.h"
#include "sim/systems/targeting.h"
#include "sim/world/entity.h"
#include "sim/world/spatial.h"

namespace cl::sim {

static base::Opt<base::Ref<Entity>> acquireCommandedTarget(base::Ref<World> world, base::Ref<Entity> e, double leash);

constexpr double HOME_TOLERANCE = 0.3;

void updateCamps(base::Ref<MatchContext> /*ctx*/, base::Ref<World> world) {
  for (const auto& camp : world->camps) {
    if (camp->respawnTick < 0 || world->tick < camp->respawnTick) continue;
    camp->respawnTick = -1;
    for (const auto& id : camp->members) {
      const auto e = *getEntity(world, id);
      e->alive = true;
      e->team = TEAM_NEUTRAL;
      e->hp = e->maxHp;
      e->x = e->homeX;
      e->y = e->homeY;
      e->prevX = e->x;
      e->prevY = e->y;
      e->targetId = 0;
      e->killer = base::none;
      stopMoving(e);
    }
  }
}

/** Finds the nearest visible enemy Operative or Drone within `leash` of the monster's home post (Operatives preferred). */
static base::Opt<base::Ref<Entity>> acquireCommandedTarget(base::Ref<World> world, base::Ref<Entity> e, double leash) {
  const auto leash2 = leash * leash;
  const auto found = queryRadius(world->spatial, e->homeX, e->homeY, leash + 3, world->queryScratch);
  base::Opt<base::Ref<Entity>> best = base::none;
  double bestRank = 99;
  double bestD = base::Infinity;
  for (double i = 0; i < found.length(); i++) {
    const auto u = found[i];
    if ((u->kind != EntityKind::operative && u->kind != EntityKind::drone) || !isEnemyTarget(e, u)) continue;
    const auto hdx = u->x - e->homeX;
    const auto hdy = u->y - e->homeY;
    if (hdx * hdx + hdy * hdy > leash2) continue;
    const double rank = u->kind == EntityKind::operative ? 0 : 1;
    const auto d2 = distSq(e, u);
    if (!best || rank < bestRank || (rank == bestRank && (d2 < bestD || (d2 == bestD && u->id < best->id)))) {
      best = u;
      bestRank = rank;
      bestD = d2;
    }
  }
  return best;
}

/** Neutrals attack whoever hit their camp, as long as that unit stays within the leash around their post. */
void updateNeutrals(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto rules = ctx->rules->camps;
  const auto list = world->entities;
  for (double i = 0; i < list.length(); i++) {
    const auto e = list[i];
    if (e->kind != EntityKind::neutral || !e->alive || e->inert) continue;
    const auto wrecker = e->id == world->wrecker->entityId;
    const auto leash = wrecker ? ctx->rules->wrecker->leash : rules->leash;
    const auto leash2 = leash * leash;
    // Camp monsters under forced movement (taunt/charm/fear): respect the CC within the camp leash.
    if (!wrecker && base::bitAnd(e->cc, CC_FORCED) != 0) {
      const auto fc = forcedControl(base::make<ForcedControlWorld>({.statuses = world->statuses}), e);
      if (fc && fc->kind == ForcedControlResultKind::taunt && base::bitAnd(e->cc, CC_TAUNT) != 0) {
        const auto src = getEntity(world, fc->sourceId);
        const auto hdx = src ? src->x - e->homeX : base::Infinity;
        const auto hdy = src ? src->y - e->homeY : base::Infinity;
        e->targetId = src && isAttackable(*src) && hdx * hdx + hdy * hdy <= leash2 ? src->id : 0;
      } else {
        e->targetId = 0;
      }
      stopMoving(e);
      continue;
    }
    auto t = getEntity(world, e->targetId);
    if (e->team != TEAM_NEUTRAL) {
      const auto effect = world->statuses.find([&](base::Ref<Status> s) { return s->kind == StatusKind::commandeer && s->targetId == e->id; });
      const auto controller = effect ? getEntity(world, effect->exec->ownerId) : base::none;
      if (!effect || !controller || !controller->alive) {
        // Commander died or status vanished: immediately return camp monster to neutral.
        removeStatuses(base::make<Rt>({.ctx = ctx, .world = world}),
                       [&](base::Ref<Status> s) { return s->targetId == e->id && s->kind == StatusKind::commandeer; });
        flushDirty(base::make<Rt>({.ctx = ctx, .world = world}));
        t = base::none;
      } else {
        const auto explicit_ = controller->order == ORDER_ATTACK ? getEntity(world, controller->targetId) : base::none;
        const auto ownCampMate =
            explicit_ != base::none && explicit_->kind == EntityKind::neutral && explicit_->campId >= 0 && explicit_->campId == e->campId;
        if (explicit_ && !ownCampMate && isEnemyTarget(e, *explicit_)) {
          const auto edx = explicit_->x - e->homeX;
          const auto edy = explicit_->y - e->homeY;
          t = edx * edx + edy * edy <= leash2 ? explicit_ : base::none;
        } else {
          t = base::none;
        }
        if (!t) t = acquireCommandedTarget(world, e, leash);
      }
    }
    if (t) {
      const auto dx = t->x - e->homeX;
      const auto dy = t->y - e->homeY;
      if (!t->alive || t->removed || dx * dx + dy * dy > leash2) t = base::none;
    }
    // The Wrecker shares its fire among those who fight it (objectives.ts, wreckerTarget).
    if (wrecker) t = wreckerTarget(ctx, world, e, t);
    e->targetId = t ? t->id : 0;
    if (t) {
      if (inAttackRange(e, *t))
        stopMoving(e);
      else
        steerTo(e, t->x, t->y);
      continue;
    }
    // No target: walk back to the post and recover.
    const auto dx = e->homeX - e->x;
    const auto dy = e->homeY - e->y;
    if (dx * dx + dy * dy > HOME_TOLERANCE * HOME_TOLERANCE) {
      if (!isMoving(e) || e->goalX != e->homeX || e->goalY != e->homeY) {
        if (setGoal(ctx, world, e, e->homeX, e->homeY)) {
          e->goalX = e->homeX;
          e->goalY = e->homeY;
        } else {
          steerTo(e, e->homeX, e->homeY);
        }
      }
    } else {
      stopMoving(e);
    }
    const auto regen = wrecker ? ctx->rules->wrecker->resetRegenPerTick : rules->resetRegenPerTick;
    if (e->team == TEAM_NEUTRAL && e->hp < e->maxHp) e->hp = base::min(e->maxHp, e->hp + e->maxHp * regen);
  }
}

/** Every living neutral member of the camp turns on the attacker, unless it is already fighting someone. */
void noteCampAttacked(base::Ref<World> world, base::Ref<Entity> victim, base::Ref<Entity> attacker) {
  if (attacker->team == TEAM_NEUTRAL || victim->team != TEAM_NEUTRAL) return;
  if (victim->campId < 0) {
    noteWreckerHit(world, victim, attacker);
    return;
  }
  for (const auto& id : world->camps[victim->campId]->members) {
    const auto m = getEntity(world, id);
    if (m && m->alive && m->team == TEAM_NEUTRAL && m->targetId == 0) m->targetId = attacker->id;
  }
}

/**
 * Bookkeeping after a camp member died: when the last one is gone the respawn timer starts and the camp's buff
 * falls as a pickup at the camp's post. Decision: at the post, not into the killer's hands, so that it can be
 * taken by whoever gets there first.
 */
void noteNeutralDeath(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> victim, double killerSeat) {
  if (victim->campId < 0) return;
  const auto camp = world->camps[victim->campId];
  for (const auto& id : camp->members) {
    const auto m = getEntity(world, id);
    if (m && m->alive) return;
  }
  const auto def = ctx->map->camps[camp->def];
  const auto type = ctx->rules->camps->types.get(def->type);
  camp->respawnTick = world->tick + (type ? type->respawn : ctx->rules->camps->respawn);
  world->events.push(base::make<SimEventCamp>({.type = SimEventTag::camp, .tick = world->tick, .camp = camp->def, .seat = killerSeat}));
  if (def->buff != base::none) dropPickup(ctx, world, *def->buff, def->x, def->y, 0, killerSeat >= 0 ? world->players[killerSeat]->team : -1);
}

}  // namespace cl::sim
