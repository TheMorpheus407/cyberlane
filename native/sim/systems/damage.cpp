// Damage: mitigation by type, and resolution of everything that hit within one tick.
#include "sim/systems/damage.h"
#include "sim/programs/api.h"
#include "sim/programs/charges.h"
#include "sim/programs/derive.h"
#include "sim/programs/exec.h"
#include "sim/programs/status.h"
#include "sim/programs/statusHooks.h"
#include "sim/programs/triggers.h"
#include "sim/programs/types.h"
#include "sim/systems/droneAggro.h"
#include "sim/systems/events.h"
#include "sim/systems/jungle.h"
#include "sim/systems/orders.h"
#include "sim/systems/structures.h"
#include "sim/world/entity.h"

namespace cl::sim {

static std::string attackerClass(base::Ref<DamageInstance> inst, double victimTeam);

/** damage taken = damage * base / (base + defence * (1 - pen)). Kinetic meets Plating, Tech meets Firewall, Override neither. */
double mitigate(double base_, double amount, DamageType type, double plating, double firewall, double pen) {
  const auto rawDef = type == DamageType::kinetic ? plating : type == DamageType::tech ? firewall : 0;
  const auto defence = base::max(0, rawDef) * (1 - base::min(0.6, base::max(0, pen)));
  return (amount * base_) / (base_ + defence);
}

/**
 * Applies every instance queued in this tick. All of them were launched from the state before this step, so two
 * units can kill each other in the same tick. The first lethal instance is the killing blow; to keep that from
 * always favouring the same side, the queue is read front to back on even ticks and back to front on odd ticks.
 */
void applyDamageQueue(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto q = world->damageQueue;
  const auto n = q.length();
  if (n == 0) return;
  const auto reverse = base::mod(world->tick, 2) == 1;
  for (double k = 0; k < n; k++) {
    const auto inst = q[reverse ? n - 1 - k : k];
    const auto target = getEntity(world, inst->targetId);
    if (!target) continue;
    applyDamage(ctx, world, *target, inst);
  }
  q.setLength(0);
}

/** Class of whatever dealt damage to an Operative, as recharge sources name it; "" for structures. */
static std::string attackerClass(base::Ref<DamageInstance> inst, double victimTeam) {
  if (inst->attackerSeat >= 0) return inst->attackerTeam != victimTeam ? "enemyOperative" : "";
  if (inst->sourceKind == SourceKind::drone) return inst->attackerTeam != victimTeam ? "enemyDrone" : "";
  if (inst->sourceKind == SourceKind::neutral) return "neutral";
  return "";
}

void applyDamage(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> target, base::Ref<DamageInstance> inst) {
  if (!target->alive || target->removed || target->inert || !target->vulnerable) return;
  // Invulnerability and stasis ignore all incoming damage (including Override and executes), locking their Program.
  const auto rt = base::make<Rt>({.ctx = ctx, .world = world});
  if (base::bitAnd(target->prot, base::bitOr(PROT_INVULNERABLE, PROT_STASIS)) != 0) {
    lockProgramsByStatus(rt, target, [&](std::string kind, std::string) { return kind == "invulnerable" || kind == "stasis"; });
    return;
  }
  // Blinded attackers miss their basic attacks completely.
  const auto preAttacker = getEntity(world, inst->attackerId);
  if (inst->sourceKind == SourceKind::basicAttack && preAttacker && base::bitAnd(preAttacker->cc, CC_BLIND) != 0) {
    return;
  }
  // Basic-attack evasion / block: incoming attacks miss completely (no damage, no on-hit, no lifesteal).
  if (base::bitAnd(target->prot, PROT_EVASION) != 0 &&
      (inst->sourceKind == SourceKind::basicAttack || inst->sourceKind == SourceKind::drone || inst->sourceKind == SourceKind::neutral) &&
      consumeEvasion(rt, target)) {
    return;
  }
  const auto pen = preAttacker && preAttacker->kind == EntityKind::operative ? inst->type == DamageType::kinetic ? preAttacker->kineticPen
                                                                               : inst->type == DamageType::tech  ? preAttacker->techPen
                                                                                                                 : 0
                                                                             : 0;
  double mitigated = mitigate(ctx->rules->mitigationBase, inst->amount, inst->type, target->plating, target->firewall, pen);
  if (mitigated <= 0) return;
  // Flat then percentage damage reduction (def.damage_reduction): applies to Kinetic and Tech, bypassed by Override.
  // Enforces a 15% post-mitigation floor so damage reduction never turns into full immunity or skips on-hit hooks.
  if (inst->type != DamageType::override_ && (target->dmgRedPct > 0 || target->dmgRedFlat > 0)) {
    const auto floor = mitigated * 0.15;
    mitigated = base::max(floor, base::max(0, mitigated - target->dmgRedFlat) * (1 - target->dmgRedPct));
  }
  // A vulnerable unit (st.vulnerable) takes more of everything, after Plating and Firewall.
  if (base::bitAnd(target->cc, CC_VULNERABLE) != 0) mitigated *= vulnerability(rt, target);
  // Illusions (wld.clone) take amplified damage.
  if (const auto summon = target->obj ? target->obj->tryAs<SummonObject>() : base::none;
      summon && summon->damageTakenMul.has() && *summon->damageTakenMul > 1) {
    mitigated *= *summon->damageTakenMul;
  }
  // Shields take what is left after Plating and Firewall, whatever the damage type (v2 section 10).
  const auto dealt = target->shield > 0 ? absorb(rt, target, mitigated) : mitigated;
  const auto attacker = getEntity(world, inst->attackerId);
  double nextHp = target->hp - dealt;
  // Health floor (def.health_floor): prevents Integrity from falling below the floor, even from executes.
  if (base::bitAnd(target->prot, PROT_HEALTH_FLOOR) != 0) {
    const auto floorHp = base::max(1, target->maxHp * target->hpFloor);
    if (nextHp < floorHp) nextHp = base::min(target->hp, floorHp);
  }
  const auto actualDealt = base::max(0, target->hp - nextHp);
  target->hp = nextHp;
  target->hurtTick = world->tick;
  // An Operative answers the unit that damages it (orders.ts).
  if (target->kind == EntityKind::operative && attacker && attacker->alive) noteAttacker(ctx, world, target, *attacker);
  if (actualDealt > 0 && target->kind == EntityKind::operative && target->hp > 0) lowHealthCheck(rt, target);
  // Sleep (cc.sleep) breaks immediately on taking Integrity damage; vis.disguise also drops on damage.
  if (actualDealt > 0 && target->disguise != "") breakStealth(rt, target, BreakStealthReason::damage);
  if (actualDealt > 0 && base::bitAnd(target->cc, CC_SLEEP) != 0) {
    removeStatuses(rt, [&](base::Ref<Status> s) { return s->targetId == target->id && s->kind == StatusKind::sleep; });
    deriveStats(rt, target);
  }
  emitDamage(world, target, attacker, inst, actualDealt, mitigated - dealt);
  // Record post-mitigation Integrity damage into active dmg.echo marks on the target.
  if (actualDealt > 0) recordEchoDamage(rt, target, inst->attackerId, inst->attackerTeam, actualDealt, inst->fromEcho.orElse(false));
  // Life drain (body lifesteal + def.lifesteal): heals the attacker for a share of post-mitigation Integrity damage on non-structures.
  if (actualDealt > 0 && !inst->forcedRedirect.orElse(false) && target->kind != EntityKind::structure && attacker && attacker->alive &&
      !attacker->removed && attacker->id != target->id) {
    double ls = 0;
    double bodyRate = 0;
    const auto lr = ctx->rules->lifesteal;
    if (inst->sourceKind == SourceKind::basicAttack && inst->attackerTeam != target->team) {
      ls = attacker->lifestealAtk;
      bodyRate = lr->basicAttack;
    } else if (inst->sourceKind == SourceKind::program) {
      ls = attacker->lifestealProg;
      bodyRate = lr->program;
    } else if (inst->sourceKind == SourceKind::daemon) {
      ls = attacker->lifestealDaemon;
      bodyRate = lr->daemon;
    } else if (inst->sourceKind == SourceKind::dot) {
      ls = attacker->lifestealDot;
      bodyRate = lr->dot;
    }
    const auto statusContributed = ls > attacker->baseLifesteal * bodyRate + 1e-9;
    // Uniform Drone lifesteal reduction applies to both body-stat lifesteal and def.lifesteal statuses.
    if (target->kind == EntityKind::drone) ls = base::min(0.8, ls * lr->droneFactor);
    if (ls > 0 && attacker->hp < attacker->maxHp) {
      const auto heal = base::min(attacker->maxHp - attacker->hp, applyHealCut(*attacker, actualDealt * ls));
      if (heal > 0) {
        attacker->hp += heal;
        emitHeal(world, *attacker, heal, attacker);
        if (statusContributed && attacker->kind == EntityKind::operative && attacker->seat >= 0) {
          const auto ap = world->players[attacker->seat];
          for (double i = 0; i < world->statuses.length(); i++) {
            const auto s = world->statuses[i];
            if (s->targetId == attacker->id && s->kind == StatusKind::lifesteal && !s->exec->granted.orElse(false))
              recordUsedLock(rt, ap, s->exec->prog);
          }
        }
      }
    }
  }
  // Combat participation locks active standing passives (even when shield/health-floor/armour leaves actualDealt === 0).
  if (mitigated > 0) {
    if (attacker && attacker->kind == EntityKind::operative && attacker->seat >= 0 && !inst->forcedRedirect.orElse(false)) {
      const auto ap = world->players[attacker->seat];
      for (const auto& ps : ap->programs)
        if (ps->live != base::none && !ps->granted.orElse(false)) recordUsedLock(rt, ap, ps->prog);
    }
    if (target->kind == EntityKind::operative && target->seat >= 0) {
      const auto tp = world->players[target->seat];
      for (const auto& ps : tp->programs)
        if (ps->live != base::none && !ps->granted.orElse(false)) recordUsedLock(rt, tp, ps->prog);
    }
  }
  if (target->kind == EntityKind::operative && inst->attackerTeam != target->team) {
    // The Operative behind the damage draws the fire of the victim's towers and lane Drones.
    base::Opt<base::Ref<Entity>> aggressor;
    if (inst->attackerSeat >= 0) {
      world->players[target->seat]->damagedAt.set(inst->attackerSeat, world->tick);
      if (inst->forcedRedirect.orElse(false)) {
        const auto caster = getEntity(world, world->players[inst->attackerSeat]->entityId);
        if (caster && caster->alive) aggressor = caster;
      } else if (attacker && attacker->kind == EntityKind::operative) {
        aggressor = attacker;
      }
    } else if (attacker && attacker->isSummon && attacker->srcId > 0) {
      const auto owner = getEntity(world, attacker->srcId);
      if (owner && owner->alive && owner->seat >= 0) {
        world->players[target->seat]->damagedAt.set(owner->seat, world->tick);
        aggressor = owner;
      }
    }
    if (aggressor) {
      noteOperativeAggression(world, *aggressor, target);
      callForHelp(ctx, world, *aggressor, target);
    }
  }
  if (target->kind == EntityKind::neutral && attacker && attacker->alive) noteCampAttacked(world, target, *attacker);

  // Programs: recharge sources, on-damage-taken Daemons and on-hit Daemons read hits the moment they land.
  // What they set off is queued and resolves in the Program phase of the next tick.
  if (target->kind == EntityKind::operative) {
    if (actualDealt > 0) noteDamageTaken(rt, target->seat, attackerClass(inst, target->team), actualDealt);
    if (mitigated > 0) damageTaken(rt, target, attacker, inst);
  }
  if (inst->attackerSeat >= 0 && !inst->forcedRedirect.orElse(false)) {
    const auto viaAttack = inst->sourceKind == SourceKind::basicAttack;
    if (viaAttack || inst->directHit.orElse(false)) {
      // Only basic attacks and direct active-Program hits feed rch.hit (never passive Daemons or reflected damage).
      if (viaAttack || inst->sourceKind == SourceKind::program) {
        const auto fromHitRch = !viaAttack && inst->exec.has() && *inst->exec ? programHasHitRecharge((*inst->exec)->prog) : false;
        const auto act = !viaAttack && inst->exec.has() && *inst->exec ? base::Null<base::Ref<Activation>>((*inst->exec)->act) : base::none;
        noteHit(rt, inst->attackerSeat, rechargeClass(inst->attackerTeam, target), viaAttack, inst->programId.orElse(""), fromHitRch, act);
      }
      if (viaAttack)
        attackLanded(rt, inst, target);
      else
        programHit(rt, inst, target);
    }
  }

  if (target->hp <= 0 && target->killer == base::none) {
    if (!tryRevive(rt, target)) {
      target->killer = inst;
      world->dying.push(target);
    }
  }
}

}  // namespace cl::sim
