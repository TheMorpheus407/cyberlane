// Damage: mitigation by type, and resolution of everything that hit within one tick.
import type { DamageType } from "../content/data.ts";
import type { MatchContext } from "../context.ts";
import type { DamageInstance, Entity, World } from "../types.ts";
import { CC_BLIND, CC_SLEEP, PROT_EVASION, PROT_HEALTH_FLOOR, PROT_INVULNERABLE, PROT_STASIS } from "../types.ts";
import { getEntity } from "../world/entity.ts";
import { rechargeClass } from "../programs/api.ts";
import { noteDamageTaken, noteHit, programHasHitRecharge } from "../programs/charges.ts";
import { lockProgramsByStatus, recordUsedLock } from "../programs/exec.ts";
import { attackLanded, damageTaken, lowHealthCheck, programHit } from "../programs/runtime.ts";
import { absorb, applyHealCut, breakStealth, consumeEvasion, deriveStats, recordEchoDamage, removeStatuses, tryRevive, vulnerability } from "../programs/status.ts";
import type { Rt } from "../programs/types.ts";
import { CC_VULNERABLE } from "../programs/types.ts";
import { emitDamage, emitHeal } from "./events.ts";
import { callForHelp } from "./droneAggro.ts";
import { noteCampAttacked } from "./jungle.ts";
import { noteAttacker } from "./orders.ts";
import { noteOperativeAggression } from "./structures.ts";

/** damage taken = damage * base / (base + defence * (1 - pen)). Kinetic meets Plating, Tech meets Firewall, Override neither. */
export function mitigate(base: number, amount: number, type: DamageType, plating: number, firewall: number, pen = 0): number {
  const rawDef = type === "kinetic" ? plating : type === "tech" ? firewall : 0;
  const defence = Math.max(0, rawDef) * (1 - Math.min(0.6, Math.max(0, pen)));
  return (amount * base) / (base + defence);
}

/**
 * Applies every instance queued in this tick. All of them were launched from the state before this step, so two
 * units can kill each other in the same tick. The first lethal instance is the killing blow; to keep that from
 * always favouring the same side, the queue is read front to back on even ticks and back to front on odd ticks.
 */
export function applyDamageQueue(ctx: MatchContext, world: World): void {
  const q = world.damageQueue;
  const n = q.length;
  if (n === 0) return;
  const reverse = world.tick % 2 === 1;
  for (let k = 0; k < n; k++) {
    const inst = q[reverse ? n - 1 - k : k];
    const target = getEntity(world, inst.targetId);
    if (!target) continue;
    applyDamage(ctx, world, target, inst);
  }
  q.length = 0;
}

/** Class of whatever dealt damage to an Operative, as recharge sources name it; "" for structures. */
function attackerClass(inst: DamageInstance, victimTeam: number): string {
  if (inst.attackerSeat >= 0) return inst.attackerTeam !== victimTeam ? "enemyOperative" : "";
  if (inst.sourceKind === "drone") return inst.attackerTeam !== victimTeam ? "enemyDrone" : "";
  if (inst.sourceKind === "neutral") return "neutral";
  return "";
}

export function applyDamage(ctx: MatchContext, world: World, target: Entity, inst: DamageInstance): void {
  if (!target.alive || target.removed || target.inert || !target.vulnerable) return;
  // Invulnerability and stasis ignore all incoming damage (including Override and executes), locking their Program.
  const rt: Rt = { ctx, world };
  if ((target.prot & (PROT_INVULNERABLE | PROT_STASIS)) !== 0) {
    lockProgramsByStatus(rt, target, (kind) => kind === "invulnerable" || kind === "stasis");
    return;
  }
  // Blinded attackers miss their basic attacks completely.
  const preAttacker = getEntity(world, inst.attackerId);
  if (inst.sourceKind === "basicAttack" && preAttacker && (preAttacker.cc & CC_BLIND) !== 0) {
    return;
  }
  // Basic-attack evasion / block: incoming attacks miss completely (no damage, no on-hit, no lifesteal).
  if (
    (target.prot & PROT_EVASION) !== 0 &&
    (inst.sourceKind === "basicAttack" || inst.sourceKind === "drone" || inst.sourceKind === "neutral") &&
    consumeEvasion(rt, target)
  ) {
    return;
  }
  const pen =
    preAttacker && preAttacker.kind === "operative"
      ? inst.type === "kinetic"
        ? preAttacker.kineticPen
        : inst.type === "tech"
          ? preAttacker.techPen
          : 0
      : 0;
  let mitigated = mitigate(ctx.rules.mitigationBase, inst.amount, inst.type, target.plating, target.firewall, pen);
  if (mitigated <= 0) return;
  // Flat then percentage damage reduction (def.damage_reduction): applies to Kinetic and Tech, bypassed by Override.
  // Enforces a 15% post-mitigation floor so damage reduction never turns into full immunity or skips on-hit hooks.
  if (inst.type !== "override" && (target.dmgRedPct > 0 || target.dmgRedFlat > 0)) {
    const floor = mitigated * 0.15;
    mitigated = Math.max(floor, Math.max(0, mitigated - target.dmgRedFlat) * (1 - target.dmgRedPct));
  }
  // A vulnerable unit (st.vulnerable) takes more of everything, after Plating and Firewall.
  if ((target.cc & CC_VULNERABLE) !== 0) mitigated *= vulnerability(rt, target);
  // Illusions (wld.clone) take amplified damage.
  if (target.obj !== null && target.obj.type === "summon" && target.obj.damageTakenMul !== undefined && target.obj.damageTakenMul > 1) {
    mitigated *= target.obj.damageTakenMul;
  }
  // Shields take what is left after Plating and Firewall, whatever the damage type (v2 section 10).
  const dealt = target.shield > 0 ? absorb(rt, target, mitigated) : mitigated;
  const attacker = getEntity(world, inst.attackerId);
  let nextHp = target.hp - dealt;
  // Health floor (def.health_floor): prevents Integrity from falling below the floor, even from executes.
  if ((target.prot & PROT_HEALTH_FLOOR) !== 0) {
    const floorHp = Math.max(1, target.maxHp * target.hpFloor);
    if (nextHp < floorHp) nextHp = Math.min(target.hp, floorHp);
  }
  const actualDealt = Math.max(0, target.hp - nextHp);
  target.hp = nextHp;
  target.hurtTick = world.tick;
  // An Operative answers the unit that damages it (orders.ts).
  if (target.kind === "operative" && attacker && attacker.alive) noteAttacker(ctx, world, target, attacker);
  if (actualDealt > 0 && target.kind === "operative" && target.hp > 0) lowHealthCheck(rt, target);
  // Sleep (cc.sleep) breaks immediately on taking Integrity damage; vis.disguise also drops on damage.
  if (actualDealt > 0 && target.disguise !== "") breakStealth(rt, target, "damage");
  if (actualDealt > 0 && (target.cc & CC_SLEEP) !== 0) {
    removeStatuses(rt, (s) => s.targetId === target.id && s.kind === "sleep");
    deriveStats(rt, target);
  }
  emitDamage(world, target, attacker, inst, actualDealt, mitigated - dealt);
  // Record post-mitigation Integrity damage into active dmg.echo marks on the target.
  if (actualDealt > 0) recordEchoDamage(rt, target, inst.attackerId, inst.attackerTeam, actualDealt, inst.fromEcho === true);
  // Life drain (body lifesteal + def.lifesteal): heals the attacker for a share of post-mitigation Integrity damage on non-structures.
  if (actualDealt > 0 && !inst.forcedRedirect && target.kind !== "structure" && attacker && attacker.alive && !attacker.removed && attacker.id !== target.id) {
    let ls = 0;
    let bodyRate = 0;
    const lr = ctx.rules.lifesteal;
    if (inst.sourceKind === "basicAttack" && inst.attackerTeam !== target.team) {
      ls = attacker.lifestealAtk;
      bodyRate = lr.basicAttack;
    } else if (inst.sourceKind === "program") {
      ls = attacker.lifestealProg;
      bodyRate = lr.program;
    } else if (inst.sourceKind === "daemon") {
      ls = attacker.lifestealDaemon;
      bodyRate = lr.daemon;
    } else if (inst.sourceKind === "dot") {
      ls = attacker.lifestealDot;
      bodyRate = lr.dot;
    }
    const statusContributed = ls > attacker.baseLifesteal * bodyRate + 1e-9;
    // Uniform Drone lifesteal reduction applies to both body-stat lifesteal and def.lifesteal statuses.
    if (target.kind === "drone") ls = Math.min(0.8, ls * lr.droneFactor);
    if (ls > 0 && attacker.hp < attacker.maxHp) {
      const heal = Math.min(attacker.maxHp - attacker.hp, applyHealCut(attacker, actualDealt * ls));
      if (heal > 0) {
        attacker.hp += heal;
        emitHeal(world, attacker, heal, attacker);
        if (statusContributed && attacker.kind === "operative" && attacker.seat >= 0) {
          const ap = world.players[attacker.seat];
          for (let i = 0; i < world.statuses.length; i++) {
            const s = world.statuses[i];
            if (s.targetId === attacker.id && s.kind === "lifesteal" && !s.exec.granted) recordUsedLock(rt, ap, s.exec.prog);
          }
        }
      }
    }
  }
  // Combat participation locks active standing passives (even when shield/health-floor/armour leaves actualDealt === 0).
  if (mitigated > 0) {
    if (attacker && attacker.kind === "operative" && attacker.seat >= 0 && !inst.forcedRedirect) {
      const ap = world.players[attacker.seat];
      for (const ps of ap.programs) if (ps.live !== null && !ps.granted) recordUsedLock(rt, ap, ps.prog);
    }
    if (target.kind === "operative" && target.seat >= 0) {
      const tp = world.players[target.seat];
      for (const ps of tp.programs) if (ps.live !== null && !ps.granted) recordUsedLock(rt, tp, ps.prog);
    }
  }
  if (target.kind === "operative" && inst.attackerTeam !== target.team) {
    // The Operative behind the damage draws the fire of the victim's towers and lane Drones.
    let aggressor: Entity | undefined;
    if (inst.attackerSeat >= 0) {
      world.players[target.seat].damagedAt[inst.attackerSeat] = world.tick;
      if (inst.forcedRedirect) {
        const caster = getEntity(world, world.players[inst.attackerSeat].entityId);
        if (caster && caster.alive) aggressor = caster;
      } else if (attacker && attacker.kind === "operative") {
        aggressor = attacker;
      }
    } else if (attacker && attacker.isSummon && attacker.srcId > 0) {
      const owner = getEntity(world, attacker.srcId);
      if (owner && owner.alive && owner.seat >= 0) {
        world.players[target.seat].damagedAt[owner.seat] = world.tick;
        aggressor = owner;
      }
    }
    if (aggressor) {
      noteOperativeAggression(world, aggressor, target);
      callForHelp(ctx, world, aggressor, target);
    }
  }
  if (target.kind === "neutral" && attacker && attacker.alive) noteCampAttacked(world, target, attacker);

  // Programs: recharge sources, on-damage-taken Daemons and on-hit Daemons read hits the moment they land.
  // What they set off is queued and resolves in the Program phase of the next tick.
  if (target.kind === "operative") {
    if (actualDealt > 0) noteDamageTaken(rt, target.seat, attackerClass(inst, target.team), actualDealt);
    if (mitigated > 0) damageTaken(rt, target, attacker, inst);
  }
  if (inst.attackerSeat >= 0 && !inst.forcedRedirect) {
    const viaAttack = inst.sourceKind === "basicAttack";
    if (viaAttack || inst.directHit === true) {
      // Only basic attacks and direct active-Program hits feed rch.hit (never passive Daemons or reflected damage).
      if (viaAttack || inst.sourceKind === "program") {
        const fromHitRch = !viaAttack && inst.exec ? programHasHitRecharge(inst.exec.prog) : false;
        const act = !viaAttack && inst.exec ? inst.exec.act : null;
        noteHit(rt, inst.attackerSeat, rechargeClass(inst.attackerTeam, target), viaAttack, inst.programId ?? "", fromHitRch, act);
      }
      if (viaAttack) attackLanded(rt, inst, target);
      else programHit(rt, inst, target);
    }
  }

  if (target.hp <= 0 && target.killer === null) {
    if (!tryRevive(rt, target)) {
      target.killer = inst;
      world.dying.push(target);
    }
  }
}
