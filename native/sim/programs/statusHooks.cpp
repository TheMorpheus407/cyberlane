// Combat, expiry, cleanse, stealth, echo, and revive hooks operating on `world.statuses`.
#include "sim/programs/statusHooks.h"

#include "sim/context.h"
#include "sim/programs/derive.h"
#include "sim/programs/exec.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

/**
 * Factor on the damage a unit takes while it is vulnerable (st.vulnerable): 1 plus the strongest share among
 * its statuses of that kind. Called by the damage step only for units that carry the flag.
 */
double vulnerability(base::Ref<Rt> rt, base::Ref<Entity> target) {
  double most = 0;
  const auto list = rt->world->statuses;
  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (s->targetId == target->id && s->kind == StatusKind::vulnerable && s->value > most) most = s->value;
  }
  return 1 + most;
}

/**
 * Shields take damage before Integrity, oldest shield first, whatever the damage type (v2 section 10: Override
 * bypasses Plating and Firewall only). Returns the damage that is left.
 */
double absorb(base::Ref<Rt> rt, base::Ref<Entity> target, double amount) {
  if (target->shield <= 0) return amount;
  const auto list = rt->world->statuses;
  double left = amount;
  for (double i = 0; i < list.length() && left > 0; i++) {
    const auto s = list[i];
    if (s->targetId != target->id || s->kind != StatusKind::shield || s->value <= 0) continue;
    const auto take = base::min(s->value, left);
    s->value -= take;
    left -= take;
    target->shield -= take;
    // A spent shield ends now; the status list drops it in its next pass.
    if (s->value <= 0) s->until = rt->world->tick;
  }
  if (target->shield < 0) target->shield = 0;
  return left;
}

/**
 * One pass over all statuses per tick: ends what has run out or lost its unit, and returns the statuses whose
 * pulse is due (damage and healing over time), which the caller resolves through their blocks.
 */
void expireStatuses(base::Ref<Rt> rt, base::Array<base::Ref<Status>> due) {
  const auto world = rt->world;
  const auto list = world->statuses;
  double w = 0;
  for (double r = 0; r < list.length(); r++) {
    const auto s = list[r];
    const auto t = getEntity(world, s->targetId);
    if (!t || !t->alive || t->removed) {
      markDirty(rt, s->targetId);
      continue;
    }
    // A pulse that falls on the last tick of the status still happens: two seconds at half a second are four.
    if (s->interval > 0 && world->tick >= s->next && world->tick <= s->until) {
      s->next += s->interval;
      due.push(s);
    }
    if (world->tick >= s->until) {
      markDirty(rt, s->targetId);
      continue;
    }
    list.set(w++, s);
  }
  list.setLength(w);
}

/**
 * Spell shield (def.spell_shield): negates one hostile Program/Daemon activation hitting `target`, including every
 * sibling effect of that same activation resolving on the same tick. Returns true if the effect was blocked.
 */
bool consumeSpellShield(base::Ref<Rt> rt, base::Ref<Entity> target, base::Ref<Exec> x) {
  if (base::bitAnd(target->prot, PROT_SPELL_SHIELD) == 0) return false;
  const auto tick = rt->world->tick;
  const auto list = rt->world->statuses;
  // Already blocking this activation on this tick (multi-effect Program): block sibling effects too.
  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (s->targetId == target->id && s->kind == StatusKind::spell_shield && s->stacks == x->act->id && s->next == tick) return true;
  }
  // Consume one charge of the oldest active spell shield.
  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (s->targetId != target->id || s->kind != StatusKind::spell_shield || s->value <= 0 || tick >= s->until) continue;
    s->value -= 1;
    s->stacks = x->act->id;
    s->next = tick;
    if (s->value <= 0) {
      // Keep until tick + 1 so sibling effects of the same activation queued this tick are also blocked.
      s->until = tick + 1;
    }
    if (target->kind == EntityKind::operative && target->seat >= 0 && s->exec->seat == target->seat && s->exec->granted != true) {
      recordUsedLock(rt, rt->world->players[target->seat], s->exec->copySource.orElse(s->exec->prog));
    }
    markDirty(rt, target->id);
    return true;
  }
  return false;
}

/**
 * Basic-attack evasion/block (def.evasion): returns true if an incoming basic attack misses. Status value 0 means
 * unlimited evasion for the duration; value > 0 counts remaining blocked attacks.
 */
bool consumeEvasion(base::Ref<Rt> rt, base::Ref<Entity> target) {
  if (base::bitAnd(target->prot, PROT_EVASION) == 0) return false;
  const auto tick = rt->world->tick;
  const auto list = rt->world->statuses;
  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (s->targetId == target->id && s->kind == StatusKind::evasion && s->value == 0 && tick < s->until) {
      if (target->kind == EntityKind::operative && target->seat >= 0 && s->exec->seat == target->seat && s->exec->granted != true) {
        recordUsedLock(rt, rt->world->players[target->seat], s->exec->copySource.orElse(s->exec->prog));
      }
      return true;
    }
  }
  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (s->targetId != target->id || s->kind != StatusKind::evasion || s->value <= 0 || tick >= s->until) continue;
    s->value -= 1;
    if (s->value <= 0) {
      s->value = -1;
      s->until = tick;
      markDirty(rt, target->id);
    }
    if (target->kind == EntityKind::operative && target->seat >= 0 && s->exec->seat == target->seat && s->exec->granted != true) {
      recordUsedLock(rt, rt->world->players[target->seat], s->exec->copySource.orElse(s->exec->prog));
    }
    return true;
  }
  return false;
}

/**
 * Cleanse (def.cleanse): removes hostile CC (never airborne, suppress, or stasis) and, with scope "all", hostile
 * debuffs, vulnerabilities, DoTs, reveals, healing reductions, echoes, stuck fuses, and enemy marks.
 */
double cleanseStatuses(base::Ref<Rt> rt, base::Ref<Entity> target, CleanseStatusesScope scope) {
  double removed = 0;
  removeStatuses(rt, [&](base::Ref<Status> s) {
    if (s->targetId != target->id || s->exec->team == target->team) return false;
    const auto hit =
        CLEANSE_CC_KINDS().has(base::str(s->kind)) || (scope == CleanseStatusesScope::all && CLEANSE_ALL_EXTRA().has(base::str(s->kind)));
    if (hit) removed++;
    return hit;
  });
  return removed;
}

/** Scales incoming healing by the target's active st.heal_reduction (0..0.85). */
double applyHealCut(base::Ref<Entity> target, double amount) {
  if (amount <= 0 || target->healCut <= 0) return amount;
  return amount * (1 - target->healCut);
}

/**
 * Breaks stealth/camouflage/disguise on hostile action (attacking or casting) or breaks disguise on taking damage.
 * Re-derives stats immediately so same-tick vision and events see the revealed state.
 */
void breakStealth(base::Ref<Rt> rt, base::Ref<Entity> e, BreakStealthReason reason) {
  if (e->stealth == 0 && e->disguise == "") return;
  if (reason == BreakStealthReason::damage) {
    if (e->disguise == "") return;
    removeStatuses(rt, [&](base::Ref<Status> s) { return s->targetId == e->id && s->kind == StatusKind::disguise; });
  } else {
    removeStatuses(rt, [&](base::Ref<Status> s) {
      return s->targetId == e->id && (s->kind == StatusKind::stealth || s->kind == StatusKind::camouflage || s->kind == StatusKind::disguise);
    });
  }
  deriveStats(rt, e);
}

/** Feeds post-mitigation Integrity damage into active dmg.echo marks on `target`. */
void recordEchoDamage(base::Ref<Rt> rt, base::Ref<Entity> target, double attackerId, double attackerTeam, double dealt, bool fromEcho) {
  if (dealt <= 0 || fromEcho || target->statusCount == 0) return;
  const auto list = rt->world->statuses;
  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (s->targetId != target->id || s->kind != StatusKind::echo || rt->world->tick >= s->until) continue;
    if (s->stat == "team") {
      if (attackerTeam == s->exec->team) s->value += dealt;
    } else if (attackerId == s->exec->ownerId) {
      s->value += dealt;
    }
  }
}

/**
 * Intercepts lethal damage if `target` holds an active `def.revive` status: prevents death completely (no kill/assist
 * bounty, no death count, no trg.on_death), places target in `reviving` stasis for `delay`, then restores `hpPct`.
 */
bool tryRevive(base::Ref<Rt> rt, base::Ref<Entity> target) {
  if (target->kind != EntityKind::operative || target->statusCount == 0) return false;
  const auto list = rt->world->statuses;
  base::Opt<base::Ref<Status>> found = base::none;
  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (s->targetId == target->id && s->kind == StatusKind::revive && rt->world->tick < s->until) {
      found = s;
      break;
    }
  }
  if (!found) return false;
  const auto delaySecs = found->ax.orElse(2);
  const auto hpPct = found->value;
  const auto exec = found->exec;
  const auto node = exec->prog->nodes[found->node];
  removeStatuses(rt, [&](base::Ref<Status> s) { return s == *found; });
  cleanseStatuses(rt, target, CleanseStatusesScope::all);
  target->hp = 1;
  target->killer = base::none;
  const auto d = base::max(1, base::round(delaySecs * rt->ctx->rules->tickRate));
  addStatus(rt, exec, node, target, StatusKind::reviving, base::make<StatusOptions>({.value = hpPct, .ticks = d, .interval = d}));
  deriveStats(rt, target);
  return true;
}

/** Active forced-movement status on `e` (taunt, forced_attack, charm or fear), or null. */
base::Null<base::Ref<ForcedControlResult>> forcedControl(base::Ref<ForcedControlWorld> world, base::Ref<Entity> e) {
  if (base::bitAnd(e->cc, base::bitOr(base::bitOr(CC_TAUNT, CC_FEAR), CC_CHARM)) == 0) return base::none;
  for (double i = 0; i < world->statuses.length(); i++) {
    const auto s = world->statuses[i];
    if (s->targetId != e->id) continue;
    if (s->kind == StatusKind::taunt || s->kind == StatusKind::forced_attack || s->kind == StatusKind::charm || s->kind == StatusKind::fear) {
      return base::make<ForcedControlResult>({.kind = *base::enumFrom<ForcedControlResultKind>(base::str(s->kind)),
                                              .sourceId = s->anchorId.orElse(s->exec->ownerId),
                                              .casterSeat = s->exec->seat,
                                              .casterTeam = s->exec->team});
    }
  }
  return base::none;
}

/** True if the unit cannot act at all right now: stunned, airborne, sleeping, suppressed, in stasis, or being pushed around. */
bool disabled(base::Ref<Entity> e) {
  return base::bitAnd(e->cc, CC_HARD) != 0 || base::bitAnd(e->prot, PROT_STASIS) != 0 || (e->dispTicks > 0 && e->dispKind == 3);
}

}  // namespace cl::sim
