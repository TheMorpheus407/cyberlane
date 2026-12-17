// The Program runtime: lifecycle hooks and the per-tick queue phase.
// Casting/equipping live in casting.ts; triggered Daemons live in triggers.ts; execution helpers live in exec.ts.
#include "sim/programs/runtime.h"
#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/casting.h"
#include "sim/programs/charges.h"
#include "sim/programs/derive.h"
#include "sim/programs/exec.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/status.h"
#include "sim/programs/statusHooks.h"
#include "sim/programs/types.h"
#include "sim/programs/zones.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

static void resolveNode(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<FxCtx> c);

// ---- life and death ---------------------------------------------------------------------------------------------

/** An Operative died: its casts end, its always-on effects end, its statuses are gone. Charges stay as they are. */
void ownerDied(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> e) {
  cancelCasting(rt, player, "died");
  player->copy = base::none;
  player->lastSeenCast.set(0, base::none);
  player->lastSeenCast.set(1, base::none);
  for (const auto& ps : player->programs) {
    stopStanding(rt, ps);
    ps->stage = 0;
  }
  for (const auto& ps : player->granted) stopStanding(rt, ps);
  clearStatusesOf(rt, e);
  e->dispTicks = 0;
  e->busyUntil = 0;
  flushDirty(rt);
}

void ownerRespawned(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> e) {
  e->aliveSince = rt->world->tick;
  e->hurtTick = -1;
  e->stillSince = rt->world->tick;
  for (const auto& ps : player->programs.concat(player->granted)) {
    if (ps->prog->kind == ProgramKind::passive && ps->live == base::none && hasStanding(ps->prog)) startStanding(rt, player, ps);
  }
}

/** A Drone or neutral died: its statuses go with it. */
void unitDied(base::Ref<Rt> rt, base::Ref<Entity> e) {
  clearStatusesOf(rt, e);
  e->dispTicks = 0;
}

// ---- the Program phase of a tick --------------------------------------------------------------------------------

/**
 * True when a trigger runs `n` itself: `n` stands in the trigger's slot, or below it only in conditions and delays,
 * which hand on the trigger's unit. Then no delivery chose that unit for `n`.
 */
static bool runByTrigger(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> n) {
  auto cur = n;
  while (cur->parent >= 0) {
    const auto holder = nodes[cur->parent];
    if (holder->spec->category == Category::trigger) return true;
    const auto open = cur->slot.find('[');
    const auto ss = holder->spec->slots.get(open == std::string::npos ? cur->slot : cur->slot.substr(0, open));
    if (!ss || ss->target != SlotSpecTarget::inherit) return false;
    cur = holder;
  }
  return false;
}

static void resolveNode(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<FxCtx> c) {
  const auto spec = n->spec;
  if (!spec->resolve) return;
  if (spec->category == Category::effect && (spec->hostile.orElse(false) || spec->helpful.orElse(false))) {
    auto t = liveUnit(rt, c->targetId);
    if (spec->helpful.orElse(false) && (c->targetId == 0 || ((!t || t->team != x->team) && runByTrigger(x->prog->nodes, n)))) {
      // A helpful effect without a delivery lands on the owner: alone in a cast or a passive, and where a trigger
      // runs it itself. The unit a trigger names is an enemy (the one hit, or the one that hurt the owner), which a
      // helpful effect never serves, so a shield or a heal in an on-hit Daemon is the owner's.
      const auto o = *getEntity(rt->world, x->ownerId);
      if (!o->alive) return;
      c->targetId = o->id;
      t = o;
    }
    if (!t) return;
    const bool enemy = t->team != x->team;
    // No friendly fire. The one exception is the owner, when the definition itself chose it (del.self).
    if (spec->hostile.orElse(false) && !enemy && !(c->self && t->id == x->ownerId)) return;
    if (spec->helpful.orElse(false) && enemy) return;
    // Spell shield negates the next hostile Program/Daemon activation hitting the target (including sibling effects).
    if (spec->hostile.orElse(false) && enemy && consumeSpellShield(rt, *t, x)) return;
  }
  const auto resolved = n->scales ? resolveScaledNodeForEntity(n, ownerOf(rt, x), rt->ctx->rules->tickRate) : n;
  (*spec->resolve)(rt, resolved, c, x);
}

/** Resolves everything in the queue, in order, enforcing an isolated per-seat tick budget so one player's flood never drops another's effects. */
void drain(base::Ref<Rt> rt) {
  const auto q = rt->world->fxQueue;
  const auto resolved = base::Array<double>::filled(rt->world->players.length(), 0);
  double i = 0;
  while (i < q.length()) {
    const auto ev = q[i++];
    const double seat = ev->exec->seat;
    if (seat >= 0 && seat < resolved.length()) {
      if (resolved[seat] >= SEAT_TICK_LIMIT) continue;
      resolved.set(seat, resolved[seat] + 1);
    }
    resolveNode(rt, ev->exec, ev->exec->prog->nodes[ev->node], ev->c);
    if (rt->world->statusDirty.length() > 0) flushDirty(rt);
  }
  q.setLength(0);
  rt->world->seatFxQueued.fill(0);
}

/**
 * The Program phase of a tick, after movement, shots and new attacks, before damage is applied:
 *  1. per player in seat order: wind-ups and channels, toggles, periodic triggers;
 *  2. recharge by time, standing still, cover and distance;
 *  3. statuses: expiry, pulses of damage and healing over time;
 *  4. zones, telegraphs and traps in id order;
 *  5. delayed effects that are due;
 *  6. the queue is resolved front to back; changed stats are derived uniformly after each node.
 */
void updatePrograms(base::Ref<Rt> rt) {
  const auto world = rt->world;
  for (const auto& player : world->players) {
    if (player->usedLocks.length() > 0) {
      double w = 0;
      for (double i = 0; i < player->usedLocks.length(); i++) {
        if (player->usedLocks[i]->until > world->tick) player->usedLocks.set(w++, player->usedLocks[i]);
      }
      player->usedLocks.setLength(w);
    }
    if (player->copy && player->copy->until <= world->tick) player->copy = base::none;
    const auto e = ownerEntity(rt, player);
    if (player->casting != base::none || player->channel != base::none) updateCasting(rt, player, e);
    if (player->programs.length() > 0) updateStanding(rt, player, e, player->programs);
    if (player->granted.length() > 0) updateStanding(rt, player, e, player->granted);
  }
  tickCharges(rt);
  const base::Array<base::Ref<Status>> due;
  expireStatuses(rt, due);
  if (world->statusDirty.length() > 0) flushDirty(rt);
  for (double i = 0; i < due.length(); i++) {
    const auto s = due[i];
    const auto node = s->exec->prog->nodes[s->node];
    const auto t = getEntity(world, s->targetId);
    if (t && node->spec->pulse) {
      const auto resolved = node->scales ? resolveScaledNodeForEntity(node, ownerOf(rt, s->exec), rt->ctx->rules->tickRate) : node;
      (*node->spec->pulse)(rt, resolved, s, *t);
    }
  }
  tickZones(rt);
  const auto delayed = world->fxDelayed;
  double k = 0;
  while (k < delayed.length() && delayed[k]->due <= world->tick) k++;
  if (k > 0) {
    for (double i = 0; i < k; i++) world->fxQueue.push(delayed[i]);
    delayed.splice(0, k);
  }
  drain(rt);
  flushDirty(rt);
}

/** Queues a node of a Program outside a cast, for tests and tools. */
void queueNode(base::Ref<Rt> rt, base::Ref<Exec> x, double node, base::Ref<FxCtx> c) {
  enqueue(rt, x, node, c);
}

}  // namespace cl::sim
