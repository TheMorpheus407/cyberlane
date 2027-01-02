// Entity construction and bookkeeping (ids, aliases, removal).
#include "sim/world/entity.h"

#include "sim/math/hash.h"
#include "sim/math/prng.h"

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

/**
 * Removes any active disguise aliases when vis.disguise ends or breaks. A body in sight whose public handle an illusion
 * carries (revealIllusion) goes on under the one it had as a Drone.
 */
void clearDisguiseAliases(base::Ref<World> world, base::Ref<Entity> e) {
  for (const double team : {0, 1}) {
    if (e->disguiseAlias[team] == 0) continue;
    if (e->alias[team] == 0 && seenByTeam(e, team))
      e->alias.set(team, e->disguiseAlias[team]);
    else
      world->teams[team]->entityOfAlias.del(e->disguiseAlias[team]);
    e->disguiseAlias.set(team, 0);
  }
}

/** True when `e` is currently disguised as an allied Drone from `team`'s point of view (and not revealed). */
bool isDisguisedFrom(base::Ref<Entity> e, double team) {
  return e->team != team && e->disguise != "" && base::bitAnd(e->revealed, base::shl(1, team)) == 0;
}

/** Handle under which `team` sees `e` right now (disguise alias while hidden as a Drone, otherwise real alias). */
double displayAlias(base::Ref<Entity> e, double team) {
  if (e->disguiseAlias[team] != 0 && (isDisguisedFrom(e, team) || e->alias[team] == 0)) {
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
 * Snapshots owner appearance onto a newly spawned `wld.decoy` or `wld.clone` so enemy views never live-read an unseen
 * owner's state from fog. The enemies get no handle for it before they see it (revealIllusion).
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
  illusion->aliveSince = world->tick;
}

/** True if enemies are shown the entity as its owner's Operative (`setupIllusion`). */
bool isIllusion(base::Ref<Entity> e) {
  return e->obj && e->obj->is<SummonObject>() && e->obj->as<SummonObject>()->illusion.has();
}

bool shownAsItself(base::Ref<Entity> e, double team) {
  return seenByTeam(e, team) && !isDisguisedFrom(e, team);
}

EntityKind shownKind(base::Ref<Entity> e, double team) {
  if (e->team == team) return e->kind;
  if (isDisguisedFrom(e, team)) return EntityKind::drone;
  return isIllusion(e) ? EntityKind::operative : e->kind;
}

/** A number in [0, 1) that nobody can work out from the tick, the ids and the numbers before it: each is a new mix of the seed. */
static double illusionDraw(base::Ref<World> world, base::Ref<Entity> illusion, double team) {
  const auto h = createHasher();
  h->int_(world->seed);
  h->int_(world->tick);
  h->int_(illusion->id);
  h->int_(team);
  return createPrng(base::parseInt(base::slice(h->digest(), 0, 8), 16))->next();
}

/**
 * The first time `team` sees an illusion of an enemy: it gets a handle, and it is settled which of the bodies carries the
 * one the team already knew. Nothing but what the team saw may follow from that:
 * - the owner is out of its sight (or in it as a Drone): the illusion, as the owner would if it came into sight. No new
 *   handle is used up, or the one missing in front of the next unit would give the illusion away; the owner gets one
 *   when it is seen itself (grantOwnAlias);
 * - the owner has been in sight and the illusion joins it: the owner, whose handle does not change for that;
 * - they appear at once, or the illusion was cast in sight, where the owner's own handle may move to it: a draw decides,
 *   and among the owner and all its illusions of this moment every order of the handles is as likely as any other. Of
 *   illusions cast in sight one after the other each draws with the owner alone: the newest handle is then more often the
 *   owner's or the last illusion's than an earlier one's.
 */
void revealIllusion(base::Ref<World> world, base::Ref<Entity> illusion, double team, bool ownerWasShown, base::Array<base::Ref<Entity>> drawn) {
  const auto owner = getEntity(world, illusion->srcId);
  const double known = owner ? owner->alias[team] : 0;
  const auto handles = world->teams[team]->entityOfAlias;
  if (known != 0 && !shownAsItself(*owner, team)) {
    owner->alias.set(team, 0);
    illusion->alias.set(team, known);
    handles.set(known, illusion->id);
    return;
  }
  const auto fresh = grantAlias(world, illusion, team);
  if (known == 0) return;
  const bool castNow = world->tick - illusion->aliveSince <= 1;
  if (ownerWasShown && !castNow) return;
  // One step of a shuffle (Fisher and Yates): the newcomer changes places with one of the bodies before it or keeps its
  // own. A coin between the owner and each illusion in turn would leave the newest handle with the owner too often.
  const auto bodies = drawn.filter([&](base::Ref<Entity> e) { return e->srcId == illusion->srcId; });
  bodies.unshift(*owner);
  drawn.push(illusion);
  const double place = base::floor(illusionDraw(world, illusion, team) * (bodies.length() + 1));
  if (place == bodies.length()) return;
  const auto other = bodies[place];
  const double taken = other->alias[team];
  other->alias.set(team, fresh);
  illusion->alias.set(team, taken);
  handles.set(fresh, other->id);
  handles.set(taken, illusion->id);
}

/** The handle of a unit `team` sees as itself: an Operative without one takes its public handle if no illusion holds that. */
void grantOwnAlias(base::Ref<World> world, base::Ref<Entity> e, double team) {
  if (e->alias[team] != 0) return;
  const auto handles = world->teams[team]->entityOfAlias;
  const double roster = e->kind == EntityKind::operative && e->seat >= 0 ? world->players[e->seat]->rosterAlias[team] : 0;
  if (roster == 0 || handles.has(roster)) {
    grantAlias(world, e, team);
    return;
  }
  e->alias.set(team, roster);
  handles.set(roster, e->id);
}

/**
 * An Operative whose illusion took over its public handle (PlayerInfo.entityId) takes it back once no illusion holds it
 * any more, and only while the enemies do not see the Operative: neither the end of an illusion they did not see nor a
 * handle that changes before their eyes tells them which body is the real one.
 */
void restoreRosterAliases(base::Ref<World> world) {
  for (double i = 0; i < world->players.length(); i++) {
    const auto p = world->players[i];
    const double opp = p->team == 0 ? 1 : 0;
    const auto roster = p->rosterAlias[opp];
    const auto handles = world->teams[opp]->entityOfAlias;
    const auto owner = getEntity(world, p->entityId);
    if (!owner || owner->alias[opp] == roster || shownAsItself(*owner, opp) || handles.has(roster)) continue;
    if (owner->alias[opp] != 0) handles.del(owner->alias[opp]);
    owner->alias.set(opp, roster);
    handles.set(roster, owner->id);
  }
}

/** Drops entities marked as removed, keeping id order. */
void sweepRemoved(base::Ref<World> world) {
  const auto list = world->entities;
  double w = 0;
  for (double r = 0; r < list.length(); r++) {
    const auto e = list[r];
    if (e->removed) {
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
