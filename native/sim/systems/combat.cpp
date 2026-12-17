// Basic attacks: launching them, and projectiles in flight.
#include "sim/systems/combat.h"
#include "sim/context.h"
#include "sim/programs/blocks/split.h"
#include "sim/programs/statusHooks.h"
#include "sim/systems/events.h"
#include "sim/systems/swing.h"
#include "sim/systems/targeting.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/spatial.h"

namespace cl::sim {

static SourceKind sourceKindOf(base::Ref<Entity> e);
static bool cannotAttack(base::Ref<Entity> e, double tick);
static base::Opt<base::Array<base::Ref<DamageInstanceRiders>>> takeRiders(base::Ref<World> world, base::Ref<Entity> e);
static bool standsAlone(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> s);
static void splash(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> target, base::Ref<DamageInstance> inst);

constexpr double PROJECTILE_RADIUS = 0.15;

static SourceKind sourceKindOf(base::Ref<Entity> e) {
  if (e->isSummon) return SourceKind::summon;
  if (e->kind == EntityKind::operative) return SourceKind::basicAttack;
  if (e->kind == EntityKind::drone) return SourceKind::drone;
  if (e->kind == EntityKind::structure) return SourceKind::structure;
  return SourceKind::neutral;
}

/** A unit that is stunned, airborne, sleeping, suppressed, disarmed, feared, charmed, polymorphed, in stasis, pushed, or busy does not attack. */
static bool cannotAttack(base::Ref<Entity> e, double tick) {
  return base::bitAnd(e->cc, CC_NO_ATTACK) != 0 || base::bitAnd(e->prot, PROT_STASIS) != 0 || tick < e->busyUntil ||
         (e->dispTicks > 0 && e->dispKind == DISP_PUSH);
}

/**
 * Effects that ride on this attack (del.attack): every empowering status of the attacker gives one of its
 * attacks to this launch. Returns undefined if there are none, which is the case for everything but Operatives
 * that just cast such a Program.
 */
static base::Opt<base::Array<base::Ref<DamageInstanceRiders>>> takeRiders(base::Ref<World> world, base::Ref<Entity> e) {
  if (e->statusCount == 0) return base::none;
  base::Opt<base::Array<base::Ref<DamageInstanceRiders>>> riders = base::none;
  for (const auto& s : world->statuses) {
    if (s->targetId != e->id || s->kind != StatusKind::empower || s->value < 1 || world->tick >= s->until) continue;
    if (!riders) riders = base::Array<base::Ref<DamageInstanceRiders>>{};
    (*riders).push(base::make<DamageInstanceRiders>({.exec = s->exec, .node = s->node}));
    s->value--;
    // Used up: the status list drops it in its next pass.
    if (s->value < 1) s->until = world->tick;
  }
  return riders;
}

/**
 * Every unit whose attack is ready and whose target stands in range attacks. A melee hit is queued for this
 * tick; a ranged attack becomes a projectile. The damage amount is fixed at launch; mitigation applies on impact.
 * Decision: a basic attack reads the attacker's stats when it is launched.
 */
void fireAttacks(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto droneOnStructure = ctx->rules->waves->droneStructureDamageFactor;
  const auto droneOnOperative = ctx->rules->waves->droneOperativeDamageFactor.orElse(1);
  const auto list = world->entities;
  const auto n = list.length();
  for (double i = 0; i < n; i++) {
    const auto e = list[i];
    if (!e->alive || e->atkDamage <= 0) continue;
    if (e->kind == EntityKind::operative) {
      if (!swingReleases(world, e, cannotAttack(e, world->tick))) continue;
    } else if (e->targetId == 0 || world->tick < e->atkReadyTick || cannotAttack(e, world->tick))
      continue;
    const auto t = getEntity(world, e->targetId);
    // An Operative's started attack is released wherever its target has gone (swing.ts).
    if (!t || !isAttackable(*t) || (e->kind != EntityKind::operative && !inAttackRange(e, *t))) continue;
    base::Null<base::Ref<ForcedControlResult>> forced = base::none;
    if (e->kind == EntityKind::operative && t->team == e->team) {
      if (!(t->kind == EntityKind::drone && e->allowOwn)) {
        forced = forcedControl(base::make<ForcedControlWorld>({.statuses = world->statuses}), e);
        if (!forced || forced->kind != ForcedControlResultKind::forced_attack || forced->sourceId != t->id) continue;
      }
    }
    e->atkReadyTick = world->tick + e->atkCooldown;
    if (e->stealth > 0 || e->disguise != "") breakStealth(base::make<Rt>({.ctx = ctx, .world = world}), e, BreakStealthReason::act);
    // An Operative that attacks stays visible through cover for a while (spec v3 section 7, concealment).
    if (e->kind == EntityKind::operative) e->exposedUntil = world->tick + ctx->rules->revealAfterActTicks;
    const auto fdx = t->x - e->x;
    const auto fdy = t->y - e->y;
    const auto fd = base::sqrt(fdx * fdx + fdy * fdy);
    if (fd > 1e-6) {
      e->facingX = fdx / fd;
      e->facingY = fdy / fd;
    }
    if (e->kind == EntityKind::structure && t->kind == EntityKind::drone && ctx->rules->waves->loneStructureCooldownFactor != 1 &&
        standsAlone(ctx, world, e)) {
      e->atkReadyTick = world->tick + base::max(1, base::round(e->atkCooldown * ctx->rules->waves->loneStructureCooldownFactor));
    }
    const auto riders = e->kind == EntityKind::operative && t->team != e->team ? takeRiders(world, e) : base::none;
    const auto extraTargets = e->kind == EntityKind::operative && t->team != e->team
                                  ? splitVolleyTargets(base::make<Rt>({.ctx = ctx, .world = world}), e, *t, riders)
                                  : base::none;
    emitAttack(world, e, *t, extraTargets);
    // Summons are Program effects: they deal Program structure damage (structureDamageFactor) to structures
    // and take 2x damage from defensive structures so renewable summons cannot tank Relays cheaply.
    double atkAmount = e->kind == EntityKind::drone && t->kind == EntityKind::structure
                           ? e->atkDamage * (e->isSummon ? ctx->rules->programs->structureDamageFactor : droneOnStructure)
                           : e->atkDamage;
    if (e->kind == EntityKind::structure && t->isSummon) atkAmount *= 2;
    // Wave rule `droneOperativeDamageFactor`: what a lane Drone's attack does to an Operative.
    if (e->kind == EntityKind::drone && !e->isSummon && t->kind == EntityKind::operative) atkAmount *= droneOnOperative;
    // Deterministic cadence critical strike on Operative basic attacks against non-structures.
    bool critical = false;
    if (e->kind == EntityKind::operative && t->kind != EntityKind::structure && e->critChance > 0) {
      e->critAcc += e->critChance;
      if (e->critAcc >= 1 - 1e-9) {
        e->critAcc = base::max(0, e->critAcc - 1);
        atkAmount *= ctx->rules->critMultiplier;
        critical = true;
      }
    }
    Team attackerTeam = e->team;
    double attackerSeat = e->seat;
    bool forcedRedirect = false;
    if (forced != base::none) {
      attackerTeam = forced->casterTeam;
      attackerSeat = forced->casterSeat;
      forcedRedirect = true;
    } else if (e->kind == EntityKind::neutral && e->team != TEAM_NEUTRAL) {
      const auto cmd = world->statuses.find([&](base::Ref<Status> s) { return s->kind == StatusKind::commandeer && s->targetId == e->id; });
      if (cmd) {
        attackerTeam = cmd->exec->team;
        attackerSeat = cmd->exec->seat;
      }
    }
    const auto inst = base::make<DamageInstance>({
        .targetId = t->id,
        // Wave rule `droneStructureDamageFactor`: what a Drone's attack does to a structure.
        .amount = atkAmount,
        .type = e->atkType,
        .sourceKind = sourceKindOf(e),
        .attackerId = e->id,
        .attackerTeam = attackerTeam,
        .attackerSeat = attackerSeat,
        .programId = base::none,
        .tick = world->tick,
        .forcedRedirect = forcedRedirect ? base::Opt<bool>(true) : base::none,
        .critical = critical ? base::Opt<bool>(critical) : base::none,
    });
    if (riders) inst->riders = riders;
    if (e->projSpeed <= 0) {
      world->damageQueue.push(inst);
      splash(ctx, world, *t, inst);
    } else {
      const auto p = addEntity(world, EntityKind::projectile, "basic", forcedRedirect ? attackerTeam : e->team, e->x, e->y);
      p->radius = PROJECTILE_RADIUS;
      p->speed = e->projSpeed;
      p->targetId = t->id;
      p->srcId = e->id;
      p->payload = inst;
    }
  }
}

/** Wave rule `loneStructureCooldownFactor`: true if no living Drone of the structure's team is within the guard range. */
static bool standsAlone(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> s) {
  const auto range = ctx->rules->waves->guardRange;
  const auto found = queryRadius(world->spatial, s->x, s->y, range + 1, world->queryScratch);
  for (double i = 0; i < found.length(); i++) {
    const auto e = found[i];
    if (e->kind != EntityKind::drone || !e->alive || e->removed || e->team != s->team) continue;
    const auto dx = e->x - s->x;
    const auto dy = e->y - s->y;
    const auto reach = range + e->radius;
    if (dx * dx + dy * dy <= reach * reach) return false;
  }
  return true;
}

/**
 * Wave rule `structureSplashRadius`: a structure's shot that lands on a Drone also damages the other Drones of
 * that team within the radius (centre to edge), for a share of its damage. Off at radius 0.
 */
static void splash(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> target, base::Ref<DamageInstance> inst) {
  const auto radius = ctx->rules->waves->structureSplashRadius;
  if (radius <= 0 || inst->sourceKind != SourceKind::structure || target->kind != EntityKind::drone) return;
  const auto found = queryRadius(world->spatial, target->x, target->y, radius + 1, world->queryScratch);
  const base::Array<base::Ref<Entity>> near{};
  for (double i = 0; i < found.length(); i++) {
    const auto e = found[i];
    if (e->kind != EntityKind::drone || !e->alive || e->removed || e->team != target->team || e->id == target->id) continue;
    const auto dx = e->x - target->x;
    const auto dy = e->y - target->y;
    const auto reach = radius + e->radius;
    if (dx * dx + dy * dy <= reach * reach) near.push(e);
  }
  near.sort([](base::Ref<Entity> p, base::Ref<Entity> q) { return p->id - q->id; });
  for (const auto& e : near) {
    const auto copy = base::make<DamageInstance>(*inst);
    copy->targetId = e->id;
    copy->amount = inst->amount * ctx->rules->waves->structureSplashShare;
    world->damageQueue.push(copy);
  }
}

/**
 * Basic attacks are targeted, not projectiles: once released, a shot follows its target
 * until it hits. Distance, leaving attack range, sight, dashes, blinks and the attacker's death do not end it,
 * and nothing that treats projectiles applies to it (projectile barriers, Walls and Enclosures that stop shots,
 * sidestepping). Only the target ends it: its death or removal, or its being untargetable or in stasis when
 * the shot would move. The entity in flight is what the views show of the attack. Shots of Programs carry an
 * `obj`, are moved by programs/objects.ts and stay projectiles.
 */
void moveProjectiles(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto list = world->entities;
  for (double i = 0; i < list.length(); i++) {
    const auto p = list[i];
    if (p->kind != EntityKind::projectile || p->removed || p->obj != base::none) continue;
    const auto t = getEntity(world, p->targetId);
    if (!t || !t->alive || t->removed || base::bitAnd(t->prot, base::bitOr(PROT_UNTARGETABLE, PROT_STASIS)) != 0) {
      p->removed = true;
      continue;
    }
    const auto dx = t->x - p->x;
    const auto dy = t->y - p->y;
    const auto d = base::sqrt(dx * dx + dy * dy);
    const auto nx = d - t->radius <= p->speed ? t->x : p->x + (dx / d) * p->speed;
    const auto ny = d - t->radius <= p->speed ? t->y : p->y + (dy / d) * p->speed;
    if (d - t->radius <= p->speed) {
      p->x = t->x;
      p->y = t->y;
      p->removed = true;
      if (p->payload) {
        world->damageQueue.push(*p->payload);
        splash(ctx, world, *t, *p->payload);
      }
    } else {
      p->x = nx;
      p->y = ny;
    }
  }
}

}  // namespace cl::sim
