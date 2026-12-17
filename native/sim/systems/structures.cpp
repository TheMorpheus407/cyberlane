// Structures: order of vulnerability, the Gate cycle, the Core's fire rate, and the target rule of towers.
#include "sim/systems/structures.h"

#include "sim/systems/events.h"
#include "sim/systems/targeting.h"
#include "sim/world/entity.h"
#include "sim/world/spatial.h"

namespace cl::sim {

namespace {
CL_ENUM_DECLARED(NearestKind);
}

static bool validTowerTarget(base::Ref<Entity> s, base::Opt<base::Ref<Entity>> t);
static base::Opt<base::Ref<Entity>> nearest(base::Ref<World> world, base::Ref<Entity> s, NearestKind kind);

constexpr double MAX_TARGET_RADIUS = 1;

/**
 * Brings downed Gates back, then recomputes which structures may be damaged:
 * - a Node or Gate once every structure before it on its lane is down;
 * - the Core while at least one Gate of its team is down.
 * Also sets the Core's attack interval: slower while all of its team's Gates are down.
 */
void updateStructureState(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto rules = ctx->rules;
  const auto list = world->structures;
  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (!s->alive && s->restoreTick >= 0 && world->tick >= s->restoreTick) {
      s->alive = true;
      s->hp = s->maxHp * rules->gate->returnFraction;
      s->restoreTick = -1;
      s->atkReadyTick = world->tick + s->atkCooldown;
      world->events.push(base::make<SimEventStructure>({
          .type = SimEventTag::structure,
          .tick = world->tick,
          .structureId = s->id,
          .mapId = ctx->map->structures[i]->id,
          .change = StructureChange::restored,
          .byTeam = -1,
      }));
      emitStructureChange(world, s, StructureChange::restored);
    }
  }
  for (const auto& s : list) {
    if (!s->alive) {
      s->vulnerable = false;
      continue;
    }
    if (s->tier == TIER()[StructureKind::core]) {
      double gates = 0;
      double gatesDown = 0;
      for (const auto& o : list) {
        if (o->team == s->team && o->tier == TIER()[StructureKind::gate]) {
          gates++;
          if (!o->alive) gatesDown++;
        }
      }
      s->vulnerable = gatesDown > 0;
      // Decision: "both Gates down" needs two Gates; with a single Gate (Backstreet) the Core keeps its rate.
      const bool slowed = gates >= 2 && gatesDown == gates;
      const double base_ = rules->structures[StructureKind::core]->attack->cooldown;
      s->atkCooldown = slowed ? base::round(base_ / rules->coreAllGatesDownRateFactor) : base_;
    } else {
      bool open = true;
      for (const auto& o : list) {
        if (o->team == s->team && o->lane == s->lane && o->tier < s->tier && o->alive) open = false;
      }
      s->vulnerable = open;
    }
  }
}

static bool validTowerTarget(base::Ref<Entity> s, base::Opt<base::Ref<Entity>> t) {
  return t != base::none && (t->kind == EntityKind::drone || t->kind == EntityKind::operative) && isEnemyTarget(s, *t) && inAttackRange(s, *t);
}

namespace {
CL_ENUM(NearestKind, drone, operative);
}

static base::Opt<base::Ref<Entity>> nearest(base::Ref<World> world, base::Ref<Entity> s, NearestKind kind) {
  const auto found = queryRadius(world->spatial, s->x, s->y, s->atkRange + MAX_TARGET_RADIUS, world->queryScratch);
  base::Opt<base::Ref<Entity>> best = base::none;
  double bestD = 0;
  for (double i = 0; i < found.length(); i++) {
    const auto t = found[i];
    if (t->kind != base::enumFrom<EntityKind>(base::str(kind)) || !validTowerTarget(s, t)) continue;
    const double d2 = distSq(s, t);
    if (!best || d2 < bestD || (d2 == bestD && t->id < best->id)) {
      best = t;
      bestD = d2;
    }
  }
  return best;
}

/**
 * Towers prefer Drones. An enemy Operative that damages an allied Operative while standing in range draws the
 * tower's fire (aggroId, set in the damage step) until it dies, leaves the range or drops out of sight.
 */
void updateStructureTargets(base::Ref<MatchContext> /*ctx*/, base::Ref<World> world) {
  for (const auto& s : world->structures) {
    if (!s->alive) {
      s->targetId = 0;
      s->aggroId = 0;
      continue;
    }
    const auto aggro = getEntity(world, s->aggroId);
    if (validTowerTarget(s, aggro)) {
      s->targetId = aggro->id;
      continue;
    }
    s->aggroId = 0;
    auto t = getEntity(world, s->targetId);
    if (!validTowerTarget(s, t)) t = base::none;
    if (!t || t->kind == EntityKind::operative) {
      const auto drone = nearest(world, s, NearestKind::drone);
      t = drone.has() ? drone : t.has() ? t : nearest(world, s, NearestKind::operative);
    }
    s->targetId = t ? t->id : 0;
  }
}

/** Called for every damage instance an Operative deals to an enemy Operative. */
void noteOperativeAggression(base::Ref<World> world, base::Ref<Entity> attacker, base::Ref<Entity> victim) {
  for (const auto& s : world->structures) {
    if (s->alive && s->team == victim->team && attacker->alive && inAttackRange(s, attacker)) s->aggroId = attacker->id;
  }
}

}  // namespace cl::sim
