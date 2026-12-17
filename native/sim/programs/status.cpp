// Statuses: everything that sits on a unit for a while (control, buffs, shields, damage over time, stacks).
// All statuses of a match live in `world.statuses` in creation order. A unit's current stats are derived from
// its base stats and its statuses whenever the set changes; nothing is snapshotted beyond what a status stores.
#include "sim/programs/status.h"

#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/uptime.h"
#include "sim/world/entity.h"

namespace cl::sim {

static base::Set<std::string> CC_STATUS_KINDS();
static base::Set<std::string> BOSS_IMMUNE_STATUS_KINDS();
static base::Ref<Status> dummyStatus(StatusKind kind, base::Ref<Entity> target, base::Ref<Exec> x, base::Ref<CNode> n, double tick);

/** Stats that `st.buff` and `st.debuff` may change (compute is Augment-only under base-stats-only scaling). */
base::Array<std::string> BUFF_STATS() {
  static thread_local const base::Array<std::string> value = {"weaponPower", "plating", "firewall", "fireRate", "regen"};
  return value;
}

void markDirty(base::Ref<Rt> rt, double id) {
  const auto d = rt->world->statusDirty;
  if (d.indexOf(id) < 0) d.push(id);
}

/** Statuses of one unit with a given key, or undefined. */
base::Opt<base::Ref<Status>> findStatus(base::Ref<Rt> rt, double targetId, std::string key) {
  const auto list = rt->world->statuses;
  for (double i = 0; i < list.length(); i++) {
    if (list[i]->targetId == targetId && list[i]->key == key) return list[i];
  }
  return base::none;
}

static base::Set<std::string> CC_STATUS_KINDS() {
  static thread_local const base::Set<std::string> value = {"slow",       "stun",   "root",      "airborne", "silence",  "taunt", "forced_attack",
                                                            "commandeer", "fear",   "charm",     "blind",    "disarm",   "sleep", "suppress",
                                                            "ground",     "tether", "polymorph", "break",    "time_stop"};
  return value;
}
base::Set<std::string> CLEANSE_CC_KINDS() {
  static thread_local const base::Set<std::string> value = {"slow",       "stun",   "root",      "silence", "taunt",    "forced_attack",
                                                            "commandeer", "fear",   "charm",     "blind",   "disarm",   "sleep",
                                                            "ground",     "tether", "polymorph", "break",   "time_stop"};
  return value;
}
base::Set<std::string> CLEANSE_ALL_EXTRA() {
  static thread_local const base::Set<std::string> value = {"debuff", "vulnerable", "dot", "reveal", "heal_reduction", "echo", "stick", "stack"};
  return value;
}

/** True while a unit refuses new hostile crowd control (stasis or post-cleanse CC immunity). */
bool isCcImmune(base::Ref<Entity> e) {
  return (base::bitAnd(e->prot, base::bitOr(PROT_CC_IMMUNE, PROT_STASIS))) != 0;
}

static base::Set<std::string> BOSS_IMMUNE_STATUS_KINDS() {
  static thread_local const base::Set<std::string> value =
      base::Set<std::string>::from(CC_STATUS_KINDS().values().toArray().concat(base::Array<std::string>{"stasis", "untargetable"}));
  return value;
}

static base::Ref<Status> dummyStatus(StatusKind kind, base::Ref<Entity> target, base::Ref<Exec> x, base::Ref<CNode> n, double tick) {
  return base::make<Status>({.id = 0,
                             .kind = kind,
                             .targetId = target->id,
                             .exec = x,
                             .node = n->idx,
                             .key = "",
                             .stat = "",
                             .value = 0,
                             .until = tick,
                             .next = 0,
                             .interval = 0,
                             .dist = 0,
                             .stacks = 0,
                             .mul = 1});
}

/**
 * Puts a status on a unit. Stacking policy (one rule for every kind): an application with the same key on the
 * same unit replaces the earlier one, value and duration both. Different keys coexist; how they combine is
 * decided in `deriveStats` (strongest slow, strongest haste, sums for everything else).
 * Enforces explicit objective immunities (Pit Boss Wrecker) and hard rolling-window uptime ceilings.
 */
base::Ref<Status> addStatus(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<Entity> target, StatusKind kind,
                            base::Ref<StatusOptions> o) {
  const auto world = rt->world;
  const auto hostile = target->team != x->team;
  // Pit Boss Wrecker (campId < 0) and inert objectives are immune to all CC, exile, and stasis statuses.
  if ((target->inert || isObjectiveBoss(target)) && BOSS_IMMUNE_STATUS_KINDS().has(base::str(kind))) {
    return dummyStatus(kind, target, x, n, world->tick);
  }
  // CC immunity (e.g. post-cleanse) and stasis refuse hostile CC applications.
  if (hostile && isCcImmune(target) && (CC_STATUS_KINDS().has(base::str(kind)) || CLEANSE_CC_KINDS().has(base::str(kind)))) {
    return dummyStatus(kind, target, x, n, world->tick);
  }
  const std::string key = o->key.has() ? *o->key : base::cat(x->seat, ":", x->prog->id, ":", n->idx, ":", base::str(kind));
  double ticks = o->ticks;
  double until = ticks >= FOREVER ? FOREVER : world->tick + ticks;
  if (x->expiresAt != base::none) {
    until = base::min(until, *x->expiresAt);
    if (until <= world->tick) return dummyStatus(kind, target, x, n, world->tick);
    ticks = until - world->tick;
  }
  double interval = o->interval.orElse(0);
  // Hard rolling-window uptime ceilings per unit across all sources (active, passive, periodic, scaled, or copied).
  const auto bucket = targetUptimeBucket(kind, hostile);
  if (bucket != base::none) {
    const auto hz = rt->ctx->rules->tickRate;
    if (kind == StatusKind::reviving) {
      commitUptimeTicks(target, *bucket, world->tick, base::max(1, until - world->tick), hz);
    } else {
      const auto req = ticks >= FOREVER ? base::round(12 * hz) : base::max(0, until - world->tick);
      double grant = allowedUptimeTicks(target, *bucket, world->tick, req, hz);
      const auto caster = *bucket == UptimeBucket::cc_received && target->kind == EntityKind::operative ? getEntity(world, x->ownerId) : base::none;
      if (caster && caster->kind == EntityKind::operative && grant > 0) {
        grant = allowedUptimeTicks(*caster, UptimeBucket::cc_dealt, world->tick, grant, hz);
      }
      if (grant <= 0) return dummyStatus(kind, target, x, n, world->tick);
      until = world->tick + grant;
      if (interval > grant) interval = grant;
      commitUptimeTicks(target, *bucket, world->tick, grant, hz);
      if (caster && caster->kind == EntityKind::operative) {
        commitUptimeTicks(*caster, UptimeBucket::cc_dealt, world->tick, grant, hz);
      }
    }
  }
  auto s = findStatus(rt, target->id, key);
  // A refresh does not push back a pulse that is already on its way: re-applying damage over time every half
  // second must not make it tick more slowly.
  const auto keepPulse = s != base::none && s->interval == interval && s->next > world->tick;
  const auto next = keepPulse ? s->next : interval > 0 ? world->tick + interval : 0;
  if (s) {
    s->exec = x;
    s->node = n->idx;
    s->kind = kind;
    s->value = o->value;
    s->until = until;
  } else {
    s = base::make<Status>({
        .id = world->nextStatusId++,
        .kind = kind,
        .targetId = target->id,
        .exec = x,
        .node = n->idx,
        .key = key,
        .stat = o->stat.orElse(""),
        .value = o->value,
        .until = until,
        .next = 0,
        .interval = 0,
        .dist = 0,
        .stacks = 0,
        .mul = 1,
    });
    world->statuses.push(*s);
    target->statusCount++;
  }
  s->stat = o->stat.orElse("");
  s->interval = interval;
  s->next = next;
  s->dist = o->c ? o->c->dist : 0;
  s->stacks = o->c ? o->c->stacks : 0;
  s->mul = o->c ? o->c->mul : 1;
  s->ax = o->ax;
  s->ay = o->ay;
  s->anchorId = o->anchorId;
  markDirty(rt, target->id);
  return *s;
}

/**
 * Reduces finite crowd-control durations by the target's Control resilience (`e.resilience` in percentage points,
 * 0..50). Airborne knock-ups and suppresses bypass this helper so they retain their counterplay.
 */
double ccTicks(base::Ref<Entity> target, double ticks) {
  if (ticks >= FOREVER || target->kind != EntityKind::operative || target->resilience <= 0) return ticks;
  const auto factor = base::max(0.2, 1 - target->resilience / 100);
  return base::max(1, base::round(ticks * factor));
}

/**
 * Control fatigue, a rule and not a price: hard control on an Operative lasts shorter when it follows hard
 * control closely. The unit carries a visible "fatigue" marker counting recent hard controls; each chained
 * control lasts `controlFatigueFactor^count` times its length. Returns the ticks the control lasts.
 */
double hardControlTicks(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<Entity> target, double ticks) {
  const auto settings = rt->ctx->rules->programs;
  const auto seconds = settings->controlFatigueSeconds.orElse(0);
  const auto factor = settings->controlFatigueFactor.orElse(1);
  if (seconds <= 0 || factor >= 1 || target->kind != EntityKind::operative) return ticks;
  const std::string key = "fatigue";
  const auto marker = findStatus(rt, target->id, key);
  const auto count = marker ? marker->value : 0;
  double share = 1;
  for (double i = 0; i < count; i++) share *= factor;
  const auto lasts = base::max(1, base::round(ticks * share));
  addStatus(rt, x, n, target, StatusKind::fatigue,
            base::make<StatusOptions>({.value = count + 1, .ticks = lasts + base::round(seconds * rt->ctx->rules->tickRate), .key = key}));
  return lasts;
}

/** Removes every status that matches; the units concerned get their stats derived again. */
void removeStatuses(base::Ref<Rt> rt, base::Fn<bool(base::Ref<Status> s)> match) {
  const auto list = rt->world->statuses;
  double w = 0;
  for (double r = 0; r < list.length(); r++) {
    const auto s = list[r];
    if (match(s))
      markDirty(rt, s->targetId);
    else
      list.set(w++, s);
  }
  list.setLength(w);
}

/** Drops all statuses of a unit (it died). Standing statuses return with the owner (runtime.ts). */
void clearStatusesOf(base::Ref<Rt> rt, base::Ref<Entity> e) {
  if (e->statusCount == 0) return;
  removeStatuses(rt, [&](base::Ref<Status> s) { return s->targetId == e->id; });
}

}  // namespace cl::sim
