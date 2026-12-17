// Standing orders of Operatives. A move order walks a route; an attack order closes in and keeps attacking
// until the target stops being a legal target.
//
// An Operative without an order stands guard: it attacks by itself while it merely stands, and only the stop key
// ends that. The rule, chosen after the standard of the genre (an idle hero attacks by
// itself and only the stop key ends that), with the leash of a guarding unit so that nobody is led away:
//  - Whom it takes, in this order: the enemy Operative that damaged it within the last `answerSeconds`; the
//    enemy unit in attack range nearest to it (the attack-move's rule, without neutrals: a camp or the Wrecker is
//    not woken by standing near it); another unit that damaged it (a siege Drone from outside its range, a neutral
//    it provoked); a structure in attack range. Sensors and own Drones never.
//  - How far it follows: its place is where it stood when its last order ended. An attacker is answered if it
//    can be reached without going further than `leash` metres from that place, a target taken by itself is
//    followed that far and then let go, and the Operative stays where it then is; the place does not move with it,
//    so hit after hit leads it no further.
//  - While it fights a unit it took by itself, an enemy Operative that damages it becomes its target. A target
//    the player named is never changed.
//  - `stop` (S) ends it: the Operative holds until the next move, attack or attack-move order. A walk order is
//    carried out without looking left or right; guard begins again where it ends.
//  - It takes nothing by itself while it channels (the Uplink), while it is hidden (an attack would uncover it),
//    and for `pauseSeconds` after a gap closer of its own, in which hits on it are not noted either (it does not
//    turn round where it lands; a player who orders nothing and is still attacked after that is
//    defended like anybody standing).
// The three numbers are content (balance.json, `operative.guard`; leash 5 m, answer 3 s, pause 2 s as shipped);
// without them, or with a leash of 0, there is no guard and an Operative without an order does nothing.
// Attack mode (an attack-move, and an attack order with `keep` whose target is gone) is as it was: it takes what
// comes into attack range, follows without a leash and walks on to its point; it now answers an attacker too.
#include "sim/systems/orders.h"

#include "sim/programs/statusHooks.h"
#include "sim/systems/movement.h"
#include "sim/systems/swing.h"
#include "sim/systems/targeting.h"
#include "sim/world/entity.h"
#include "sim/world/spatial.h"

namespace cl::sim {

static bool movedSince(base::Ref<Entity> e, base::Ref<Entity> target);
static base::Opt<base::Ref<Entity>> attackerToAnswer(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, double fromX,
                                                     double fromY);
static bool quiet(base::Ref<Player> player, base::Ref<Entity> e);
static base::Opt<base::Ref<Entity>> takeByItself(base::Ref<World> world, base::Ref<Entity> e, base::Opt<base::Ref<Entity>> answer, bool neutrals);
static void letGo(base::Ref<Entity> e);
static bool withinLeash(base::Ref<MatchContext> ctx, base::Ref<Entity> e, base::Ref<Entity> target);
static void guardStep(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Player> player, base::Ref<Entity> e);
static void attackMoveStep(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Player> player, base::Ref<Entity> e);

/** Ticks between two route plans while chasing a moving target. */
constexpr double CHASE_REPLAN = 6;
/** Metres the target must have moved before the chase route is planned again. */
constexpr double CHASE_TOLERANCE = 0.75;

/** Metres beyond the leash at which a standing Operative was moved by something else and its place is noted anew. */
constexpr double GUARD_SLACK = 1;

/** A new route is planned only when the target has moved noticeably since the last plan. */
static bool movedSince(base::Ref<Entity> e, base::Ref<Entity> target) {
  const double dx = target->x - e->chaseX;
  const double dy = target->y - e->chaseY;
  return dx * dx + dy * dy > CHASE_TOLERANCE * CHASE_TOLERANCE;
}

void clearOrder(base::Ref<Entity> e) {
  e->order = ORDER_NONE;
  e->targetId = 0;
  e->allowOwn = false;
  e->amActive = false;
  e->keepAttacking = false;
  e->selfTarget = false;
  e->guardPlaced = false;
  e->swingTarget = 0;
  stopMoving(e);
}

/**
 * Starts attacking `target` (it must be a legal target); the chase route is planned in the next decision step.
 * `self` says that the Operative took the target by itself.
 */
void startAttack(base::Ref<Entity> e, base::Ref<Entity> target, bool allowOwn, bool self) {
  e->order = ORDER_ATTACK;
  e->targetId = target->id;
  e->allowOwn = allowOwn;
  e->selfTarget = self;
  e->chaseTick = 0;
  // Forces a fresh route to the new target.
  e->chaseX = -1e9;
  e->chaseY = -1e9;
}

/** Metres beyond attack range searched for candidates; covers the largest body radius (structures). */
constexpr double ACQUIRE_MARGIN = 3;

/**
 * The target an attack-move takes, or undefined: among the enemy units and neutrals the team sees that are in
 * attack range (centre to edge), the one nearest to the reference point; structures only if no unit qualifies.
 * Ties go to the lower id. Rule decision (M3 merge): this is the client's M2 attack-move rule moved into the core.
 * Standing guard asks without neutrals.
 */
base::Opt<base::Ref<Entity>> acquireTarget(base::Ref<World> world, base::Ref<Entity> e, double refX, double refY, bool neutrals) {
  const auto found = queryRadius(world->spatial, e->x, e->y, e->atkRange + ACQUIRE_MARGIN, world->queryScratch);
  base::Opt<base::Ref<Entity>> best = base::none;
  double bestRank = 0;
  double bestD = 0;
  for (double i = 0; i < found.length(); i++) {
    const auto t = found[i];
    // Sensors are shot only on an explicit attack command.
    if (t->team == e->team || t->kind == EntityKind::sensor || !isAttackable(t) || !seenByTeam(t, e->team) || !inAttackRange(e, t)) continue;
    if (!neutrals && t->team == TEAM_NEUTRAL) continue;
    const double rank = t->kind == EntityKind::structure ? 1 : 0;
    const double dx = t->x - refX;
    const double dy = t->y - refY;
    const double d = dx * dx + dy * dy;
    if (!best || rank < bestRank || (rank == bestRank && (d < bestD || (d == bestD && t->id < best->id)))) {
      best = t;
      bestRank = rank;
      bestD = d;
    }
  }
  found.setLength(0);
  return best;
}

/**
 * `attacker` damaged the Operative `victim`: it is the unit the victim answers for `answerSeconds`. A Drone or
 * a neutral does not take the place of an enemy Operative that is still being answered. Hits in the pause after a
 * gap closer of its own are not noted.
 */
void noteAttacker(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> victim, base::Ref<Entity> attacker) {
  if (ctx->rules->guard->leash <= 0 || world->tick < victim->guardTick) return;
  if (attacker->team == victim->team ||
      (attacker->kind != EntityKind::operative && attacker->kind != EntityKind::drone && attacker->kind != EntityKind::neutral))
    return;
  if (attacker->kind != EntityKind::operative && victim->aggroId != attacker->id && world->tick < victim->aggroUntil) {
    const auto held = getEntity(world, victim->aggroId);
    if (held && held->alive && held->kind == EntityKind::operative) return;
  }
  victim->aggroId = attacker->id;
  victim->aggroUntil = world->tick + ctx->rules->guard->answerTicks;
}

/**
 * The unit that damaged the Operative and that it may answer: still a legal target in sight, and in attack range
 * from some point within the leash of (fromX, fromY).
 */
static base::Opt<base::Ref<Entity>> attackerToAnswer(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, double fromX,
                                                     double fromY) {
  const double leash = ctx->rules->guard->leash;
  if (leash <= 0 || e->aggroId == 0 || world->tick >= e->aggroUntil) return base::none;
  const auto t = getEntity(world, e->aggroId);
  if (!t || t->team == e->team || attackBlockReason(e, t, false) != base::none) return base::none;
  const double dx = t->x - fromX;
  const double dy = t->y - fromY;
  const double reach = leash + e->atkRange + t->radius;
  return dx * dx + dy * dy <= reach * reach ? t : base::Opt<base::Ref<Entity>>{};
}

/** True while an Operative takes nothing by itself although it has no order: channelling or hidden. */
static bool quiet(base::Ref<Player> player, base::Ref<Entity> e) {
  return player->channel != base::none || e->stealth > 0 || e->disguise != "";
}

/**
 * The target an Operative takes by itself, in the order given at the head of this file. `answer` is the attacker
 * it may answer, if any; `neutrals` says whether neutrals in range are taken (attack mode) or left alone (guard).
 */
static base::Opt<base::Ref<Entity>> takeByItself(base::Ref<World> world, base::Ref<Entity> e, base::Opt<base::Ref<Entity>> answer, bool neutrals) {
  if (answer && answer->kind == EntityKind::operative) return answer;
  const auto near = acquireTarget(world, e, e->x, e->y, neutrals);
  if (near && near->kind != EntityKind::structure) return near;
  return answer ? answer : near;
}

/** Ends an attack on a target the Operative took by itself; it stays where it is and its place stays what it was. */
static void letGo(base::Ref<Entity> e) {
  if (e->aggroId == e->targetId) e->aggroId = 0;
  e->order = ORDER_NONE;
  e->targetId = 0;
  e->allowOwn = false;
  e->selfTarget = false;
  e->swingTarget = 0;
  stopMoving(e);
}

/**
 * True while a target out of attack range may still be followed on guard: another step keeps the Operative within
 * the leash from its place, and the target can be had in range without leaving that circle.
 */
static bool withinLeash(base::Ref<MatchContext> ctx, base::Ref<Entity> e, base::Ref<Entity> target) {
  const double leash = ctx->rules->guard->leash;
  const double dx = e->x - e->guardX;
  const double dy = e->y - e->guardY;
  const double room = base::max(0, leash - e->speed);
  if (dx * dx + dy * dy >= room * room) return false;
  const double tx = target->x - e->guardX;
  const double ty = target->y - e->guardY;
  const double reach = leash + e->atkRange + target->radius;
  return tx * tx + ty * ty <= reach * reach;
}

/** Standing guard: an Operative without an order (see the head of this file). */
static void guardStep(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Player> player, base::Ref<Entity> e) {
  const double leash = ctx->rules->guard->leash;
  if (leash <= 0) return;
  // In a dash or a push it is not standing anywhere yet.
  if (e->dispTicks > 0) return;
  const double dx = e->x - e->guardX;
  const double dy = e->y - e->guardY;
  const double far = leash + GUARD_SLACK;
  if (!e->guardPlaced || dx * dx + dy * dy > far * far) {
    e->guardPlaced = true;
    e->guardX = e->x;
    e->guardY = e->y;
  }
  if (e->hold || world->tick < e->guardTick || quiet(player, e)) return;
  const auto t = takeByItself(world, e, attackerToAnswer(ctx, world, e, e->guardX, e->guardY), false);
  if (t) startAttack(e, *t, false, true);
}

/** An attack-move whose route ends this close to its point counts as arrived. */
constexpr double ARRIVED = 0.5;

/**
 * Attack mode without a target: take one that is in range or answer an attacker, else walk on to the
 * attack-move's point, else stand where the Operative is and wait for the next enemy in range (the rule:
 * whoever was attacking keeps attacking). Only another order ends attack mode.
 */
static void attackMoveStep(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Player> player, base::Ref<Entity> e) {
  const auto t = takeByItself(world, e, quiet(player, e) ? base::Opt<base::Ref<Entity>>{} : attackerToAnswer(ctx, world, e, e->x, e->y), true);
  if (t) {
    startAttack(e, *t, false, true);
    stopMoving(e);
    return;
  }
  if (e->order != ORDER_MOVE || !isMoving(e)) {
    const double dx = e->amX - e->x;
    const double dy = e->amY - e->y;
    if (e->order == ORDER_MOVE || dx * dx + dy * dy <= ARRIVED * ARRIVED || !setGoal(ctx, world, e, e->amX, e->amY)) {
      // Arrived (the route ended) or no route: it stands here; a push moves the place it stands at.
      e->order = ORDER_NONE;
      e->targetId = 0;
      e->amX = e->x;
      e->amY = e->y;
      stopMoving(e);
      return;
    }
    e->order = ORDER_MOVE;
    e->targetId = 0;
    e->allowOwn = false;
  }
}

void updateOperatives(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  for (const auto& player : world->players) {
    const auto e = *getEntity(world, player->entityId);
    if (!e->alive) continue;
    // Taunt forces the Operative to target and basic-attack the taunter; charm and fear suppress manual orders.
    if (base::bitAnd(e->cc, CC_FORCED) != 0) {
      const auto fc = forcedControl(base::make<ForcedControlWorld>({.statuses = world->statuses}), e);
      if (fc && (fc->kind == ForcedControlResultKind::taunt || fc->kind == ForcedControlResultKind::forced_attack) &&
          base::bitAnd(e->cc, CC_TAUNT) != 0) {
        const auto src = getEntity(world, fc->sourceId);
        if (src && isAttackable(*src) && (src->team == e->team) == (fc->kind == ForcedControlResultKind::forced_attack)) {
          e->order = ORDER_ATTACK;
          e->targetId = src->id;
          e->allowOwn = false;
          e->selfTarget = false;
          stopMoving(e);
        } else
          clearOrder(e);
      } else {
        stopMoving(e);
      }
      continue;
    }
    if (e->order == ORDER_ATTACK) {
      // A started attack is carried out: the Operative stands for it, wherever its target goes (swing.ts).
      if (swingOf(world, e)) {
        stopMoving(e);
        continue;
      }
      const auto t = getEntity(world, e->targetId);
      if (attackBlockReason(e, t, e->allowOwn) != base::none) {
        // The target is gone: attack mode goes on. An attack order with `keep` becomes an attack-move to where it
        // stands; without it (a script picking every target itself) the order ends.
        if (!e->amActive && !e->keepAttacking) {
          // A target taken on guard: the guard goes on from the same place.
          if (e->selfTarget)
            letGo(e);
          else
            clearOrder(e);
          continue;
        }
        if (!e->amActive) {
          e->amActive = true;
          e->amX = e->x;
          e->amY = e->y;
        }
        e->order = ORDER_NONE;
        e->targetId = 0;
        e->allowOwn = false;
        e->selfTarget = false;
        stopMoving(e);
        attackMoveStep(ctx, world, player, e);
        continue;
      }
      auto target = *t;
      // On guard (not in attack mode) the Operative is tied to its place.
      const bool guarding = e->selfTarget && !e->amActive;
      if (e->selfTarget && target->kind != EntityKind::operative && !quiet(player, e)) {
        // An enemy Operative that damages it comes before a unit it took by itself.
        const auto a = guarding ? attackerToAnswer(ctx, world, e, e->guardX, e->guardY) : attackerToAnswer(ctx, world, e, e->x, e->y);
        if (a && a->kind == EntityKind::operative) {
          startAttack(e, *a, false, true);
          target = *a;
        }
      }
      if (inAttackRange(e, target)) {
        stopMoving(e);
      } else if (guarding && !withinLeash(ctx, e, target)) {
        letGo(e);
      } else if (!isMoving(e) || (world->tick >= e->chaseTick && movedSince(e, target))) {
        e->chaseTick = world->tick + CHASE_REPLAN;
        e->chaseX = target->x;
        e->chaseY = target->y;
        if (!setGoal(ctx, world, e, target->x, target->y)) {
          if (guarding)
            letGo(e);
          else
            clearOrder(e);
        }
      }
    } else if (e->amActive) {
      attackMoveStep(ctx, world, player, e);
    } else if (e->order == ORDER_MOVE) {
      // The walk has ended: the Operative stands here from now on.
      if (!isMoving(e)) {
        e->order = ORDER_NONE;
        e->guardPlaced = false;
      }
    } else {
      guardStep(ctx, world, player, e);
    }
  }
}

}  // namespace cl::sim
