// What block modules work with at run time: the effect queue, unit queries, amounts and damage.
// Nothing here knows a concrete block.

#include "sim/programs/api.h"
#include "sim/context.h"
#include "sim/programs/scaling.h"
#include "sim/world/entity.h"
#include "sim/world/spatial.h"

namespace cl::sim {

static double droneShare(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Array<base::Ref<Entity>> units);

/** Whole ticks for a duration in seconds; a positive duration lasts at least one tick. */
double ticksOf(base::Ref<Rt> rt, double seconds) {
  if (seconds <= 0) return 0;
  return base::max(1, base::round(seconds * rt->ctx->rules->tickRate));
}

// ---- the effect queue ------------------------------------------------------------------------------------------

/**
 * Queues one node. With no delay it resolves in the current tick, after everything queued before it; with a
 * delay it resolves that many ticks later. Effects never call each other directly.
 */
void enqueue(base::Ref<Rt> rt, base::Ref<Exec> x, double node, base::Ref<FxCtx> c, double delayTicks) {
  const auto world = rt->world;
  const double seat = x->seat;
  if (delayTicks <= 0) {
    if (x->expiresAt.has() && world->tick >= *x->expiresAt) return;
    if (seat >= 0 && seat < world->seatFxQueued.length()) {
      if (world->seatFxQueued[seat] >= SEAT_TICK_LIMIT) return;
      world->seatFxQueued.set(seat, world->seatFxQueued[seat] + 1);
    }
    world->fxQueue.push(base::make<FxEvent>({.due = world->tick, .seq = world->fxSeq++, .exec = x, .node = node, .c = c}));
    return;
  }
  const double due = world->tick + delayTicks;
  if (x->expiresAt.has() && due >= *x->expiresAt) return;
  const auto list = world->fxDelayed;
  if (seat >= 0) {
    double owned = 0;
    for (double k = 0; k < list.length(); k++)
      if (list[k]->exec->seat == seat) owned++;
    if (owned >= MAX_DELAYED_PER_SEAT) return;
  }
  const auto ev = base::make<FxEvent>({.due = due, .seq = world->fxSeq++, .exec = x, .node = node, .c = c});
  // Kept ordered by due tick, then by sequence number. New events mostly belong at the end.
  double i = list.length();
  while (i > 0 && list[i - 1]->due > ev->due) i--;
  list.splice(i, 0, {ev});
}

/** Queues every child in a slot of `n`, each with its own copy of the context. */
void run(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, const std::string slot, base::Ref<FxCtx> c, double delayTicks) {
  const auto kids = n->kids.get(slot);
  if (!kids) return;
  for (double i = 0; i < kids->length(); i++) enqueue(rt, x, (*kids)[i], childCtx(c), delayTicks);
}

// ---- units ------------------------------------------------------------------------------------------------------

/** The four kinds that have a body and Integrity. */
bool isUnit(base::Ref<Entity> e) {
  return e->kind == EntityKind::operative || e->kind == EntityKind::drone || e->kind == EntityKind::neutral || e->kind == EntityKind::structure;
}

/** A living unit by id, or undefined. */
base::Opt<base::Ref<Entity>> liveUnit(base::Ref<Rt> rt, double id) {
  if (id == 0) return base::none;
  const auto e = getEntity(rt->world, id);
  return e && e->alive && !e->removed && !e->inert && isUnit(*e) ? e : base::none;
}

/** The owner's Operative. It exists for the whole match, alive or not. */
base::Ref<Entity> ownerOf(base::Ref<Rt> rt, base::Ref<Exec> x) {
  return *getEntity(rt->world, x->ownerId);
}

/** Units that can carry statuses and be moved: structures cannot. */
bool controllable(base::Ref<Entity> e) {
  return e->kind == EntityKind::operative || e->kind == EntityKind::drone || e->kind == EntityKind::neutral;
}

/** True for the Pit Boss Wrecker neutral objective (campId < 0), which is immune to all CC, displacement, exile, and execute. */
bool isObjectiveBoss(base::Ref<Entity> e) {
  return e->kind == EntityKind::neutral && e->campId < 0;
}

/** True for the captured marching Wrecker siege mech, which resists execute, swap, banish, and heavy displacement. */
bool isMarchingWrecker(base::Ref<Entity> e) {
  return e->kind == EntityKind::drone && e->subtype == "wrecker";
}

/** Class of a unit as deliveries name it in `affects`. */
std::string classOf(base::Ref<Entity> e) {
  return base::str(e->kind);
}

/**
 * Class of a unit as recharge sources name it, seen from a team: enemyOperative, enemyDrone, ownDrone, neutral,
 * or summon. Returns "" for everything else (e.g. structures or allied summons).
 */
std::string rechargeClass(double team, base::Ref<Entity> e) {
  if (e->isSummon) return e->team != team ? "summon" : "";
  if (e->kind == EntityKind::operative) return e->team != team ? "enemyOperative" : "";
  if (e->kind == EntityKind::drone) return e->team != team ? "enemyDrone" : "ownDrone";
  if (e->kind == EntityKind::neutral) return "neutral";
  return "";
}

/**
 * True if a delivery with the parameters `side` and `affects` may hit the unit. There is no friendly fire:
 * what an effect then does to the unit is filtered again by the effect itself (hostile or helpful).
 */
bool accepts(base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<Entity> e) {
  if (!e->alive || e->removed || e->inert || !isUnit(e)) return false;
  if (base::bitAnd(e->prot, base::bitOr(PROT_UNTARGETABLE, PROT_STASIS)) != 0) return false;
  const base::Json side = n->p.get("side").orElse(base::Json{});
  const bool enemy = e->team != x->team;
  if (side == "enemy" && !enemy) return false;
  if (side == "ally" && enemy) return false;
  const auto affects = n->p["affects"].asArray();
  if (affects.indexOf(base::str(e->kind)) < 0) return false;
  // Structures that cannot be damaged right now are not hit at all, so nothing stops or procs on them.
  if (e->kind == EntityKind::structure && (!enemy || !e->vulnerable)) return false;
  return true;
}

/** Living units whose body touches the circle, ordered by id. */
base::Array<base::Ref<Entity>> unitsInCircle(base::Ref<Rt> rt, double x, double y, double radius) {
  const auto found = queryRadius(rt->world->spatial, x, y, radius + MAX_UNIT_RADIUS, rt->world->queryScratch);
  const base::Array<base::Ref<Entity>> out = {};
  for (double i = 0; i < found.length(); i++) {
    const auto e = found[i];
    if (!e->alive || e->removed || !isUnit(e)) continue;
    const double dx = e->x - x;
    const double dy = e->y - y;
    const double reach = radius + e->radius;
    if (dx * dx + dy * dy <= reach * reach) out.push(e);
  }
  out.sort([](base::Ref<Entity> a, base::Ref<Entity> b) { return a->id - b->id; });
  return out;
}

/** Context for the children of a delivery that hit `e`: the unit becomes the target, its place the place. */
base::Ref<FxCtx> hitCtx(base::Ref<FxCtx> c, base::Ref<Entity> e) {
  const auto k = childCtx(c);
  k->targetId = e->id;
  k->sx = c->x;
  k->sy = c->y;
  k->x = e->x;
  k->y = e->y;
  return k;
}

/**
 * Rule variant `waveRules.areaDroneHits`: the share of its amounts that one hit of an area deals to each Drone
 * it touches. The area has that many Drones' worth of damage for Drones; if it touches more, they share it
 * equally. 1 while the variant is off or few enough Drones are touched. Only enemy Drones count and share:
 * Operatives, camps and structures in the same area take the full amount, and so do Drones of the owner's team
 * in an area that touches both sides. What a hit on a Drone sets off in turn (an explosion at the Drone, say)
 * inherits the Drone's share.
 */
static double droneShare(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Array<base::Ref<Entity>> units) {
  const double hits = rt->ctx->rules->waves->areaDroneHits;
  if (hits <= 0) return 1;
  double drones = 0;
  for (double i = 0; i < units.length(); i++)
    if (units[i]->kind == EntityKind::drone && units[i]->team != x->team && accepts(x, n, units[i])) drones++;
  return drones > hits ? hits / drones : 1;
}

/**
 * Runs the children in `slot` once for every accepted unit in the list, in id order. This is one hit of an area:
 * every delivery that touches several units at once comes through here (circle, nova, cone, line area, the
 * pulse of a zone), so the Drone share of the wave rules applies to all of them alike.
 */
double runOnUnits(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, const std::string slot, base::Ref<FxCtx> c,
                  base::Array<base::Ref<Entity>> units) {
  const double share = droneShare(rt, x, n, units);
  const bool dedupArea = !n->atCast && (n->block == "del.nova" || n->block == "del.circle" || n->block == "del.cone" || n->block == "del.line_area");
  double count = 0;
  for (double i = 0; i < units.length(); i++) {
    if (!accepts(x, n, units[i])) continue;
    if (dedupArea) {
      const std::string hitKey = base::cat("area_hit:", x->prog->id, ":", n->idx, ":", units[i]->id, ":", rt->world->tick);
      if (base::truthy(x->act->used.get(hitKey).orElse(0))) continue;
      x->act->used.set(hitKey, 1);
    }
    const auto k = hitCtx(c, units[i]);
    if (share < 1 && units[i]->kind == EntityKind::drone && units[i]->team != x->team) k->mul *= share;
    run(rt, x, n, slot, k);
    count++;
  }
  return count;
}

// ---- amounts and damage -----------------------------------------------------------------------------------------

/**
 * Evaluates an Amount now. Body-stat scaling reads strictly purchased base stats (invariant: Feedback) and is
 * capped relative to `a.flat` and the parameter's `max` (invariant: Scaling).
 */
double evalAmount(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<FxCtx> c, base::Ref<Amount> a, double max) {
  const auto o = ownerOf(rt, x);
  const double hz = rt->ctx->rules->tickRate;
  double scaled = 0;
  for (double i = 0; i < BODY_SCALE_KEYS().length(); i++) {
    const auto k = BODY_SCALE_KEYS()[i];
    const double coeff = base::field<double>(a, base::str(k));
    if (coeff != 0) scaled += coeff * readEntityStat(o, k, hz);
  }
  double v = a->flat + capAmountScaled(a, scaled, max);
  if (a->perStack != 0) v += a->perStack * c->stacks;
  if (a->perMetre != 0) v += a->perMetre * c->dist;
  return v * c->mul;
}

/**
 * Queues damage on a unit. It is applied with all other damage of the tick. `direct` marks a hit that counts
 * for recharge sources and on-hit Daemons; ticks of damage over time are not direct.
 */
void dealDamage(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<Entity> target, double amount, DamageType type, bool direct,
                bool fromEcho) {
  if (amount <= 0) return;
  // Programs deal reduced damage to structures; with the wave rule `programDroneDamageFactor` also to Drones.
  const double factor = target->kind == EntityKind::structure ? rt->ctx->rules->programs->structureDamageFactor
                        : target->kind == EntityKind::drone   ? rt->ctx->rules->waves->programDroneDamageFactor
                                                              : 1;
  const auto inst = base::make<DamageInstance>({
      .targetId = target->id,
      .amount = amount * factor,
      .type = type,
      .sourceKind = direct ? (x->reflect.orElse(false)      ? SourceKind::reflect
                              : x->kind == ExecKind::daemon ? SourceKind::daemon
                                                            : SourceKind::program)
                           : SourceKind::dot,
      .attackerId = x->ownerId,
      .attackerTeam = x->team,
      .attackerSeat = x->seat,
      .programId = x->prog->id,
      .tick = rt->world->tick,
      .exec = x,
      .node = n->idx,
      .directHit = direct,
      .fromEcho = fromEcho ? base::Opt<bool>(true) : base::none,
  });
  rt->world->damageQueue.push(inst);
}

/** Unit vector from (ax, ay) to (bx, by); the fallback direction if the two points coincide. */
std::tuple<double, double> unitVector(double ax, double ay, double bx, double by, double fx, double fy) {
  const double dx = bx - ax;
  const double dy = by - ay;
  const double d = base::sqrt(dx * dx + dy * dy);
  if (d < 1e-6) return {fx, fy};
  return {dx / d, dy / d};
}

}  // namespace cl::sim
