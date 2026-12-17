// Triggered Daemons: on-hit, on-program-hit, on-damage-taken, on-cast, on-kill, on-death, low-health, and deterministic rate triggers.
#include "sim/programs/triggers.h"
#include "sim/programs/api.h"
#include "sim/programs/exec.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

namespace {
CL_ENUM(FireChanceOfEvent, attack, program_hit, damage_taken);
}  // namespace

static void fireChanceOf(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<ProgramState>> list, FireChanceOfEvent event,
                         base::Ref<Entity> target, base::Null<base::Ref<Exec>> cause, bool reflect);
static void fireOnProgramHitOf(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<ProgramState>> list, base::Ref<Entity> target,
                               base::Ref<Exec> cause);
static void fireOnHitOf(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<ProgramState>> list, base::Ref<Entity> target,
                        double weight, base::Null<base::Ref<Exec>> cause);
static void fireOnHit(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> target, double weight, base::Null<base::Ref<Exec>> cause);
static void fireDamageTakenOf(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<ProgramState>> list, base::Ref<Entity> attacker,
                              base::Ref<DamageInstance> inst);

/**
 * Fires a triggered Daemon once, if it has a charge and can pay. `cause` is the execution whose hit set it off
 * (null for basic attacks and timers): inside one causal chain a Program enters once for free and then only as
 * often as its finite `chain` allowance says (v2 section 32).
 */
bool fireDaemon(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<ProgramState> ps, base::Null<base::Ref<Exec>> cause,
                base::Opt<base::Ref<Entity>> target, bool reflect, base::Opt<base::Ref<FireDaemonPlace>> place) {
  const auto prog = ps->prog;
  const base::Ref<CNode> trigger = *prog->trigger;
  const auto e = ownerEntity(rt, player);
  // Break (cc.break) suspends the owner's passive Programs (Daemons) for its duration (spec v3 section 7).
  if (base::bitAnd(e->cc, CC_BREAK) != 0) return false;
  const auto usedKey = base::cat(player->seat, ":", prog->id);
  base::Ref<Activation> act;
  if (cause != base::none) {
    act = cause->act;
    const auto used = act->used.get(usedKey);
    if (used == base::none) {
      act->used.set(usedKey, 0);
    } else {
      const double allowance = trigger->p.get("chain").orElse(0).asNumber();
      if (*used >= allowance) return false;
      act->used.set(usedKey, *used + 1);
    }
  } else {
    act = newActivation(rt);
    act->used.set(usedKey, 0);
  }
  if (prog->maxCharges > 0) {
    if (ps->charges < 1) return false;
    if (canPay(e, prog->cost, player->credits) != base::none) return false;
    ps->charges--;
  } else if (canPay(e, prog->cost, player->credits) != base::none) {
    return false;
  }
  pay(e, prog->cost, 1);
  payCredits(rt, player, prog->cost);
  if (!ps->granted.orElse(false)) recordUsedLock(rt, player, prog);
  const auto x = newExec(rt, player, prog, ExecKind::daemon, act, false);
  if (ps->granted.orElse(false)) x->granted = true;
  if (reflect || (cause != base::none && cause->reflect.orElse(false) == true)) x->reflect = true;
  auto c = blankCtx(place ? place->x : e->x, place ? place->y : e->y);
  c->dx = e->facingX;
  c->dy = e->facingY;
  if (target) c = hitCtx(c, *target);
  run(rt, x, trigger, "effects", c);
  return true;
}

static void fireChanceOf(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<ProgramState>> list, FireChanceOfEvent event,
                         base::Ref<Entity> target, base::Null<base::Ref<Exec>> cause, bool reflect) {
  for (const auto& ps : list) {
    const auto trigger = ps->prog->trigger;
    if (!trigger || trigger->block != "trg.chance" || trigger->p.get("on").orElse(base::Json{}) != base::str(event)) continue;
    if (target->team == player->team || trigger->p["affects"].asArray().indexOf(base::str(target->kind)) < 0) continue;
    ps->procAcc += trigger->p["pct"].asNumber();
    if (ps->procAcc < 1 - 1e-9) continue;
    ps->procAcc = base::max(0, ps->procAcc - 1);
    fireDaemon(rt, player, ps, cause, target, reflect);
  }
}

void fireOnCast(base::Ref<Rt> rt, base::Ref<Player> player) {
  const base::Array<base::Array<base::Ref<ProgramState>>> lists =
      player->granted.length() > 0 ? base::Array<base::Array<base::Ref<ProgramState>>>{player->programs, player->granted}
                                   : base::Array<base::Array<base::Ref<ProgramState>>>{player->programs};
  for (const auto& list : lists) {
    for (const auto& ps : list) {
      const auto trigger = ps->prog->trigger;
      if (!trigger || trigger->block != "trg.on_cast") continue;
      ps->nth++;
      if (ps->nth < trigger->p["every"].asNumber()) continue;
      ps->nth = 0;
      fireDaemon(rt, player, ps, base::none, base::none);
    }
  }
}

/** Fires trg.on_kill Daemons for `seat` when a kill, takedown, or last hit occurs. */
void fireOnKill(base::Ref<Rt> rt, double seat, FireOnKillEvent event, base::Ref<Entity> victim) {
  const auto player = rt->world->players.get(seat);
  if (!player) return;
  const base::Ref<Entity> e = ownerEntity(rt, *player);
  if (!e->alive) return;
  const base::Array<base::Array<base::Ref<ProgramState>>> lists =
      player->granted.length() > 0 ? base::Array<base::Array<base::Ref<ProgramState>>>{player->programs, player->granted}
                                   : base::Array<base::Array<base::Ref<ProgramState>>>{player->programs};
  for (const auto& list : lists) {
    for (const auto& ps : list) {
      const auto trigger = ps->prog->trigger;
      if (!trigger || trigger->block != "trg.on_kill" || trigger->p.get("on").orElse(base::Json{}) != base::str(event)) continue;
      if (event == FireOnKillEvent::last_hit && trigger->p["affects"].asArray().indexOf(base::str(victim->kind)) < 0) continue;
      const auto atVictim = trigger->p.get("at").orElse(base::Json{}) == "victim"
                                ? base::Opt<base::Ref<FireDaemonPlace>>(base::make<FireDaemonPlace>({.x = victim->x, .y = victim->y}))
                                : base::none;
      fireDaemon(rt, *player, ps, base::none, base::none, false, atVictim);
    }
  }
}

/** Fires trg.on_death Daemons at the dying Operative's position (only when death is not prevented by revive). */
void fireOnDeath(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> e) {
  const base::Array<base::Array<base::Ref<ProgramState>>> lists =
      player->granted.length() > 0 ? base::Array<base::Array<base::Ref<ProgramState>>>{player->programs, player->granted}
                                   : base::Array<base::Array<base::Ref<ProgramState>>>{player->programs};
  for (const auto& list : lists) {
    for (const auto& ps : list) {
      const auto trigger = ps->prog->trigger;
      if (!trigger || trigger->block != "trg.on_death") continue;
      fireDaemon(rt, player, ps, base::none, base::none, false, base::make<FireDaemonPlace>({.x = e->x, .y = e->y}));
    }
  }
}

/** Fires trg.low_health emergency Daemons when an Operative drops at or below the configured Integrity share. */
void lowHealthCheck(base::Ref<Rt> rt, base::Ref<Entity> victim) {
  if (!victim->alive || victim->removed || victim->seat < 0 || victim->maxHp <= 0) return;
  const auto player = rt->world->players.get(victim->seat);
  if (!player) return;
  const double share = victim->hp / victim->maxHp;
  const base::Array<base::Array<base::Ref<ProgramState>>> lists =
      player->granted.length() > 0 ? base::Array<base::Array<base::Ref<ProgramState>>>{player->programs, player->granted}
                                   : base::Array<base::Array<base::Ref<ProgramState>>>{player->programs};
  for (const auto& list : lists) {
    for (const auto& ps : list) {
      const auto trigger = ps->prog->trigger;
      if (!trigger || trigger->block != "trg.low_health") continue;
      if (share <= trigger->p["below"].asNumber()) fireDaemon(rt, *player, ps, base::none, base::none);
    }
  }
}

static void fireOnProgramHitOf(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<ProgramState>> list, base::Ref<Entity> target,
                               base::Ref<Exec> cause) {
  for (const auto& ps : list) {
    const auto trigger = ps->prog->trigger;
    if (!trigger || trigger->block != "trg.on_program_hit") continue;
    if (target->team == player->team || trigger->p["affects"].asArray().indexOf(base::str(target->kind)) < 0) continue;
    ps->nth++;
    if (ps->nth < trigger->p["every"].asNumber()) continue;
    ps->nth = 0;
    fireDaemon(rt, player, ps, base::Null<base::Ref<Exec>>{cause}, target);
  }
}

static void fireOnHitOf(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<ProgramState>> list, base::Ref<Entity> target,
                        double weight, base::Null<base::Ref<Exec>> cause) {
  for (const auto& ps : list) {
    const auto trigger = ps->prog->trigger;
    if (!trigger || trigger->block != "trg.on_attack_hit") continue;
    if (target->team == player->team || trigger->p["affects"].asArray().indexOf(base::str(target->kind)) < 0) continue;
    ps->procAcc += weight;
    if (ps->procAcc < 1 - 1e-9) continue;
    ps->procAcc = base::max(0, ps->procAcc - 1);
    ps->nth++;
    if (ps->nth < trigger->p["every"].asNumber()) continue;
    ps->nth = 0;
    fireDaemon(rt, player, ps, cause, target);
  }
}

/** A hit by `player` landed on `target` with the given proc weight: counts toward every on-hit Daemon. */
static void fireOnHit(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> target, double weight, base::Null<base::Ref<Exec>> cause) {
  fireOnHitOf(rt, player, player->programs, target, weight, cause);
  if (player->granted.length() > 0) fireOnHitOf(rt, player, player->granted, target, weight, cause);
}

/**
 * Called when a basic attack of an Operative has landed (damage applied or absorbed): the effects that rode on
 * the attack resolve on its target, and on-hit Daemons count the hit at full weight.
 */
void attackLanded(base::Ref<Rt> rt, base::Ref<DamageInstance> inst, base::Ref<Entity> target) {
  const auto player = rt->world->players.get(inst->attackerSeat);
  if (!player) return;
  const auto a = getEntity(rt->world, inst->attackerId);
  if (inst->riders) {
    for (const auto& r : *inst->riders) {
      const auto node = r->exec->prog->nodes[r->node];
      if (target->team == r->exec->team || node->p["affects"].asArray().indexOf(base::str(target->kind)) < 0) continue;
      const auto c = blankCtx(a ? a->x : target->x, a ? a->y : target->y);
      run(rt, r->exec, node, "onHit", hitCtx(c, target));
    }
  }
  fireOnHit(rt, *player, target, 1, base::none);
  fireChanceOf(rt, *player, player->programs, FireChanceOfEvent::attack, target, base::none, false);
  if (player->granted.length() > 0) fireChanceOf(rt, *player, player->granted, FireChanceOfEvent::attack, target, base::none, false);
}

/** Called when a direct Program hit has landed: fires on-hit Daemons (via proc), trg.on_program_hit, and trg.chance. */
void programHit(base::Ref<Rt> rt, base::Ref<DamageInstance> inst, base::Ref<Entity> target) {
  const auto x = inst->exec.orElse(base::none);
  if (!x || x->reflect.orElse(false) == true) return;
  const auto player = rt->world->players.get(inst->attackerSeat);
  if (!player) return;
  if (x->prog->proc > 0) fireOnHit(rt, *player, target, x->prog->proc, x);
  if (inst->sourceKind == SourceKind::program) {
    fireOnProgramHitOf(rt, *player, player->programs, target, *x);
    if (player->granted.length() > 0) fireOnProgramHitOf(rt, *player, player->granted, target, *x);
    fireChanceOf(rt, *player, player->programs, FireChanceOfEvent::program_hit, target, x, false);
    if (player->granted.length() > 0) fireChanceOf(rt, *player, player->granted, FireChanceOfEvent::program_hit, target, x, false);
  }
}

static void fireDamageTakenOf(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<ProgramState>> list, base::Ref<Entity> attacker,
                              base::Ref<DamageInstance> inst) {
  for (const auto& ps : list) {
    const auto trigger = ps->prog->trigger;
    if (!trigger || trigger->block != "trg.on_damage_taken") continue;
    if (trigger->p["sources"].asArray().indexOf(base::str(inst->sourceKind)) < 0) continue;
    if (trigger->p["affects"].asArray().indexOf(base::str(attacker->kind)) < 0) continue;
    fireDaemon(rt, player, ps, inst->exec.orElse(base::none), attacker, true);
  }
}

/**
 * Called when an Operative takes damage (including damage absorbed by shields). Fires reactive Daemons
 * (`trg.on_damage_taken`) back onto the attacker. Reflected damage, damage over time and structures never fire
 * this trigger, so two reactive builds cannot loop.
 */
void damageTaken(base::Ref<Rt> rt, base::Ref<Entity> victim, base::Opt<base::Ref<Entity>> attacker, base::Ref<DamageInstance> inst) {
  if (!victim->alive || victim->removed || victim->seat < 0) return;
  if (!attacker || !attacker->alive || attacker->removed || attacker->team == victim->team) return;
  if (inst->sourceKind == SourceKind::reflect || inst->sourceKind == SourceKind::dot || inst->sourceKind == SourceKind::world ||
      inst->sourceKind == SourceKind::structure)
    return;
  const auto player = rt->world->players.get(victim->seat);
  if (!player) return;
  if (player->programs.length() > 0) {
    fireDamageTakenOf(rt, *player, player->programs, *attacker, inst);
    fireChanceOf(rt, *player, player->programs, FireChanceOfEvent::damage_taken, *attacker, inst->exec.orElse(base::none), true);
  }
  if (player->granted.length() > 0) {
    fireDamageTakenOf(rt, *player, player->granted, *attacker, inst);
    fireChanceOf(rt, *player, player->granted, FireChanceOfEvent::damage_taken, *attacker, inst->exec.orElse(base::none), true);
  }
}

}  // namespace cl::sim
