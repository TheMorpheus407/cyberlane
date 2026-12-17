// Shared target rules: who may be attacked by whom.
#include "sim/systems/targeting.h"

#include "sim/programs/runtimeTypes.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

static bool isUnitKind(base::Ref<Entity> e);

// Sensors (M5) and destructible walls/traps (maxHp > 0) have Integrity and can be attacked by Operatives.
static bool isUnitKind(base::Ref<Entity> e) {
  if (e->kind == EntityKind::zone)
    return e->maxHp > 0 && e->obj != base::none && e->obj->is<ZoneObject>() &&
           (e->obj->as<ZoneObject>()->mode == ZoneObjectMode::wall || e->obj->as<ZoneObject>()->mode == ZoneObjectMode::trap);
  return e->kind == EntityKind::operative || e->kind == EntityKind::drone || e->kind == EntityKind::structure || e->kind == EntityKind::neutral ||
         e->kind == EntityKind::sensor;
}

/** Target that exists, lives and can take damage right now. */
bool isAttackable(base::Ref<Entity> t) {
  return t->alive && !t->removed && !t->inert && t->vulnerable && base::bitAnd(t->prot, base::bitOr(PROT_UNTARGETABLE, PROT_STASIS)) == 0 &&
         isUnitKind(t);
}

/** Autonomous units (Drones, structures, summons) only ever attack enemy combat units that their team sees. */
bool isEnemyTarget(base::Ref<Entity> a, base::Ref<Entity> t) {
  return isAttackable(t) && t->kind != EntityKind::sensor && t->kind != EntityKind::zone && t->team != a->team && t->team != 2 &&
         seenByTeam(t, a->team);
}

/**
 * Why an Operative may not attack a target, or null if it may. Own Drones are legal targets only with the
 * explicit `allowOwn` switch of the command (deny); nothing else on the own team can be attacked.
 */
base::Null<std::string> attackBlockReason(base::Ref<Entity> a, base::Opt<base::Ref<Entity>> t, bool allowOwn) {
  // A handle that no longer resolves and a living target out of sight must look the same to the player:
  // otherwise old handles could be probed to learn whether an unseen unit is still alive.
  if (!t || t->removed) return "notVisible";
  if (t->id == a->id) return "self";
  if (t->team == a->team) {
    if (t->kind != EntityKind::drone) return "friendly";
    if (!allowOwn) return "ownDroneNeedsAllowOwn";
  } else if (!seenByTeam(*t, a->team)) {
    return "notVisible";
  }
  if (!isUnitKind(*t)) return "notTargetable";
  // The Relay is held by standing at it; it cannot be attacked (M5; before, placeholders answered "notImplemented").
  if (t->inert) return "notTargetable";
  if (!t->alive) return "dead";
  if (base::bitAnd(t->prot, base::bitOr(PROT_UNTARGETABLE, PROT_STASIS)) != 0) return "untargetable";
  if (!t->vulnerable) return "invulnerable";
  return base::none;
}

}  // namespace cl::sim
