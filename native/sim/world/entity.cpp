// Entity construction and bookkeeping (ids, aliases, removal).
#include "sim/world/entity.h"

namespace cl::sim {

static base::Ref<Entity> blankEntity(double id, EntityKind kind, std::string subtype, Team team, double x, double y);
static void pruneLive(base::Array<base::Ref<Entity>> list);

static base::Ref<Entity> blankEntity(double id, EntityKind kind, std::string subtype, Team team, double x, double y) {
  return base::make<Entity>({
      .id = id,
      .kind = kind,
      .subtype = subtype,
      .team = team,
      .x = x,
      .y = y,
      .radius = 0,
      .alive = true,
      .removed = false,
      .alias = base::Array<double>{0, 0},
      .disguiseAlias = base::Array<double>{0, 0},
      .seenBy = team == 0   ? 1.0
                : team == 1 ? 2
                            : 0,
      .coverId = -1,
      .hp = 0,
      .maxHp = 0,
      .regen = 0,
      .plating = 0,
      .firewall = 0,
      .resilience = 0,
      .vulnerable = true,
      .inert = false,
      .speed = 0,
      .path = base::Array<double>{},
      .pathIdx = 0,
      .goalX = x,
      .goalY = y,
      .stuck = 0,
      .prevX = x,
      .prevY = y,
      .pushX = 0,
      .pushY = 0,
      .facingX = team == 1 ? -1.0 : 1,
      .facingY = 0,
      .atkDamage = 0,
      .atkType = DamageType::kinetic,
      .atkRange = 0,
      .atkCooldown = 0,
      .atkReadyTick = 0,
      .swingTarget = 0,
      .projSpeed = 0,
      .targetId = 0,
      .vision = 0,
      .thinkTick = 0,
      .seat = -1,
      .order = ORDER_NONE,
      .allowOwn = false,
      .keepAttacking = false,
      .amActive = false,
      .amX = x,
      .amY = y,
      .hold = false,
      .selfTarget = false,
      .guardPlaced = false,
      .guardX = x,
      .guardY = y,
      .guardTick = 0,
      .orderSeq = -1,
      .castSeq = -1,
      .respawnTick = -1,
      .chaseTick = 0,
      .chaseX = x,
      .chaseY = y,
      .lane = -1,
      .routeIdx = 0,
      .prefersStructures = false,
      .reward = 0,
      .tier = -1,
      .restoreTick = -1,
      .aggroId = 0,
      .aggroUntil = 0,
      .campId = -1,
      .homeX = x,
      .homeY = y,
      .srcId = 0,
      .payload = base::none,
      .expireTick = -1,
      .buffUntil = 0,
      .originTeam = -1,
      .killer = base::none,
      .baseSpeed = 0,
      .baseAtkDamage = 0,
      .baseAps = 0,
      .basePlating = 0,
      .baseFirewall = 0,
      .baseRegen = 0,
      .baseCompute = 0,
      .compute = 0,
      .bw = 0,
      .bwMax = 0,
      .bwRegen = 0,
      .en = 0,
      .enMax = 0,
      .enRegen = 0,
      .cc = 0,
      .prot = 0,
      .dmgRedPct = 0,
      .dmgRedFlat = 0,
      .hpFloor = 0,
      .healCut = 0,
      .stealth = 0,
      .stealthRadius = 0,
      .trueSight = 0,
      .disguise = "",
      .isSummon = false,
      .terrainPass = false,
      .uptime = {},
      .history = base::Array<double>{},
      .shield = 0,
      .statusCount = 0,
      .revealed = 0,
      .exposedUntil = -1,
      .detects = false,
      .resBoost = 0,
      .rechargeBoost = 0,
      .lifestealAtk = 0,
      .lifestealProg = 0,
      .lifestealDaemon = 0,
      .lifestealDot = 0,
      .baseLifesteal = 0,
      .critChance = 0,
      .critAcc = 0,
      .kineticPen = 0,
      .techPen = 0,
      .healPower = 0,
      .baseRechargeHaste = 0,
      .busyUntil = 0,
      .dispTicks = 0,
      .dispVX = 0,
      .dispVY = 0,
      .dispKind = 0,
      .walked = 0,
      .hurtTick = -1,
      .stillSince = 0,
      .sortieUntil = 0,
      .aliveSince = 0,
      .coverSince = 0,
      .obj = base::none,
  });
}

void applyUnitRules(base::Ref<Entity> e, base::Ref<UnitRules> u) {
  e->radius = u->radius;
  e->maxHp = u->maxHp;
  e->hp = u->maxHp;
  e->regen = u->regen;
  e->plating = u->plating;
  e->firewall = u->firewall;
  e->speed = u->speed;
  e->vision = u->vision;
  e->atkDamage = u->attack->damage;
  e->atkType = u->attack->type;
  e->atkRange = u->attack->range;
  e->atkCooldown = u->attack->cooldown;
  e->projSpeed = u->attack->projSpeed;
  e->baseSpeed = u->speed;
  e->baseAtkDamage = u->attack->damage;
  e->baseAps = u->attack->aps;
  e->basePlating = u->plating;
  e->baseFirewall = u->firewall;
  e->baseRegen = u->regen;
}

/** Creates an entity with the next id and appends it; ids therefore follow creation order. */
base::Ref<Entity> addEntity(base::Ref<World> world, EntityKind kind, std::string subtype, Team team, double x, double y, bool publiclyKnown) {
  const auto e = blankEntity(world->nextId++, kind, subtype, team, x, y);
  world->entities.push(e);
  world->byId.set(e->id, e);
  // A team always knows its own entities. What is public knowledge (map and roster) is known to both at once.
  if (publiclyKnown || team == 0) grantAlias(world, e, 0);
  if (publiclyKnown || team == 1) grantAlias(world, e, 1);
  return e;
}

/** Gives the entity a handle in a team's views. Handles count only what that team has seen. */
double grantAlias(base::Ref<World> world, base::Ref<Entity> e, double team) {
  if (e->alias[team] == 0) {
    const auto t = world->teams[team];
    const auto alias = t->nextAlias++;
    e->alias.set(team, alias);
    t->entityOfAlias.set(alias, e->id);
  }
  return e->alias[team];
}

/** Gives a disguised unit a fresh enemy-only Drone alias so its true Operative handle is never leaked. */
double grantDisguiseAlias(base::Ref<World> world, base::Ref<Entity> e, double team) {
  if (e->disguiseAlias[team] == 0) {
    const auto t = world->teams[team];
    const auto alias = t->nextAlias++;
    e->disguiseAlias.set(team, alias);
    t->entityOfAlias.set(alias, e->id);
  }
  return e->disguiseAlias[team];
}

/** Removes any active disguise aliases when vis.disguise ends or breaks. */
void clearDisguiseAliases(base::Ref<World> world, base::Ref<Entity> e) {
  if (e->disguiseAlias[0] != 0) {
    world->teams[0]->entityOfAlias.del(e->disguiseAlias[0]);
    e->disguiseAlias.set(0, 0);
  }
  if (e->disguiseAlias[1] != 0) {
    world->teams[1]->entityOfAlias.del(e->disguiseAlias[1]);
    e->disguiseAlias.set(1, 0);
  }
}

/** True when `e` is currently disguised as an allied Drone from `team`'s point of view (and not revealed). */
bool isDisguisedFrom(base::Ref<Entity> e, double team) {
  return e->team != team && e->disguise != "" && base::bitAnd(e->revealed, base::shl(1, team)) == 0;
}

/** Handle under which `team` sees `e` right now (disguise alias while hidden as a Drone, otherwise real alias). */
double displayAlias(base::Ref<Entity> e, double team) {
  if (isDisguisedFrom(e, team) && e->disguiseAlias[team] != 0) {
    return e->disguiseAlias[team];
  }
  return e->alias[team];
}

/** Resolves a client-supplied handle for `team`, refusing true-alias probes against an unrevealed disguised enemy. */
base::Opt<base::Ref<Entity>> resolveAlias(base::Ref<World> world, double team, double alias) {
  const auto id = world->teams[team]->entityOfAlias.get(alias);
  if (id == base::none) return base::none;
  const auto e = getEntity(world, *id);
  if (!e || e->removed) return base::none;
  if (isDisguisedFrom(*e, team) && e->disguiseAlias[team] != 0 && alias != e->disguiseAlias[team]) {
    return base::none;
  }
  return e;
}

static void pruneLive(base::Array<base::Ref<Entity>> list) {
  if (list.length() == 0) return;
  double w = 0;
  for (double r = 0; r < list.length(); r++) {
    const auto e = list[r];
    if (!e->removed && e->alive) list.set(w++, e);
  }
  list.setLength(w);
}

/**
 * Snapshots owner appearance onto a newly spawned `wld.decoy` or `wld.clone` so enemy views never live-read
 * an unseen owner's state from fog, and swaps the enemy-team alias (always from fog, 50/50 PRNG when in sight)
 * so scripts cannot filter illusions via `e.id !== view.players[seat].entityId`.
 */
void setupIllusion(base::Ref<World> world, base::Ref<Entity> owner, base::Ref<Entity> illusion, base::Ref<SummonObject> obj) {
  if (owner->kind != EntityKind::operative || owner->seat < 0) return;
  const auto player = world->players.get(owner->seat);
  const base::Array<base::Ref<IllusionSnapshotBuffs>> buffs{};
  if (player) {
    for (double i = 0; i < player->buffs.length(); i++) {
      const auto b = player->buffs[i];
      if (b->until > world->tick) buffs.push(base::make<IllusionSnapshotBuffs>({.name = b->name, .until = b->until}));
    }
  }
  obj->illusion = base::make<IllusionSnapshot>({
      .seat = owner->seat,
      .maxHp = owner->maxHp,
      .hpFrac = base::max(0.01, base::min(1, owner->hp / base::max(1, owner->maxHp))),
      .radius = owner->radius,
      .buffs = buffs,
  });
  const double opp = owner->team == 0 ? 1 : 0;
  grantAlias(world, illusion, opp);
  const double coin =
      base::bitAnd(base::ushr(base::bitXor(base::bitXor(world->seed * 2654435761, world->tick * 40503), illusion->id * 12289), 15), 1);
  const auto swap = !seenByTeam(owner, opp) || coin == 1;
  if (swap && owner->alias[opp] != 0 && illusion->alias[opp] != 0) {
    const auto aOwner = owner->alias[opp];
    const auto aIll = illusion->alias[opp];
    owner->alias.set(opp, aIll);
    illusion->alias.set(opp, aOwner);
    world->teams[opp]->entityOfAlias.set(aIll, owner->id);
    world->teams[opp]->entityOfAlias.set(aOwner, illusion->id);
  }
}

/** Drops entities marked as removed, keeping id order, and resyncs roster aliases once a player's illusions end. */
void sweepRemoved(base::Ref<World> world) {
  const auto list = world->entities;
  double w = 0;
  bool sweptIllusion = false;
  for (double r = 0; r < list.length(); r++) {
    const auto e = list[r];
    if (e->removed) {
      if (e->kind == EntityKind::drone && (e->subtype == "decoy" || e->subtype == "clone")) sweptIllusion = true;
      world->byId.del(e->id);
      if (e->alias[0] != 0) world->teams[0]->entityOfAlias.del(e->alias[0]);
      if (e->alias[1] != 0) world->teams[1]->entityOfAlias.del(e->alias[1]);
      if (e->disguiseAlias[0] != 0) world->teams[0]->entityOfAlias.del(e->disguiseAlias[0]);
      if (e->disguiseAlias[1] != 0) world->teams[1]->entityOfAlias.del(e->disguiseAlias[1]);
    } else {
      list.set(w++, e);
    }
  }
  list.setLength(w);
  if (sweptIllusion) {
    for (double i = 0; i < world->players.length(); i++) {
      const auto p = world->players[i];
      bool hasLive = false;
      for (double k = 0; k < list.length(); k++) {
        const auto u = list[k];
        if (u->alive && !u->removed && u->kind == EntityKind::drone && (u->subtype == "decoy" || u->subtype == "clone") && u->srcId == p->entityId) {
          hasLive = true;
          break;
        }
      }
      if (!hasLive) {
        const auto owner = getEntity(world, p->entityId);
        if (owner) {
          p->rosterAlias.set(0, owner->alias[0]);
          p->rosterAlias.set(1, owner->alias[1]);
        }
      }
    }
  }
  pruneLive(world->barriers);
  pruneLive(world->tempWalls);
  pruneLive(world->smokes);
  pruneLive(world->brushes);
}

base::Opt<base::Ref<Entity>> getEntity(base::Ref<World> world, double id) {
  return id == 0 ? base::none : world->byId.get(id);
}

double distSq(base::Ref<Entity> a, base::Ref<Entity> b) {
  const auto dx = a->x - b->x;
  const auto dy = a->y - b->y;
  return dx * dx + dy * dy;
}

/** Attack range is measured from the attacker's regulation centre (plus any grown chassis hull) to the target's edge. */
bool inAttackRange(base::Ref<Entity> a, base::Ref<Entity> target) {
  const auto selfExtra = a->kind == EntityKind::operative && a->radius > 0.5 ? a->radius - 0.5 : 0;
  const auto reach = a->atkRange + selfExtra + target->radius;
  return distSq(a, target) <= reach * reach;
}

/** True if `team` currently sees the entity. */
bool seenByTeam(base::Ref<Entity> e, double team) {
  return base::bitAnd(e->seenBy, base::shl(1, team)) != 0;
}

}  // namespace cl::sim
