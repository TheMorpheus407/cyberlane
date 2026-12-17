// Basic attacks: launching them, and projectiles in flight.
import type { MatchContext } from "../context.ts";
import type { DamageInstance, Entity, SourceKind, World } from "../types.ts";
import { CC_NO_ATTACK, DISP_PUSH, PROT_STASIS, PROT_UNTARGETABLE, TEAM_NEUTRAL } from "../types.ts";
import { splitVolleyTargets } from "../programs/blocks/split.ts";
import { breakStealth, forcedControl } from "../programs/status.ts";
import { addEntity, getEntity, inAttackRange } from "../world/entity.ts";
import { queryRadius } from "../world/spatial.ts";
import { emitAttack } from "./events.ts";
import { swingReleases } from "./swing.ts";
import { isAttackable } from "./targeting.ts";

const PROJECTILE_RADIUS = 0.15;

function sourceKindOf(e: Entity): SourceKind {
  if (e.isSummon) return "summon";
  if (e.kind === "operative") return "basicAttack";
  if (e.kind === "drone") return "drone";
  if (e.kind === "structure") return "structure";
  return "neutral";
}

/** A unit that is stunned, airborne, sleeping, suppressed, disarmed, feared, charmed, polymorphed, in stasis, pushed, or busy does not attack. */
function cannotAttack(e: Entity, tick: number): boolean {
  return (e.cc & CC_NO_ATTACK) !== 0 || (e.prot & PROT_STASIS) !== 0 || tick < e.busyUntil || (e.dispTicks > 0 && e.dispKind === DISP_PUSH);
}

/**
 * Effects that ride on this attack (del.attack): every empowering status of the attacker gives one of its
 * attacks to this launch. Returns undefined if there are none, which is the case for everything but Operatives
 * that just cast such a Program.
 */
function takeRiders(world: World, e: Entity): DamageInstance["riders"] {
  if (e.statusCount === 0) return undefined;
  let riders: DamageInstance["riders"];
  for (const s of world.statuses) {
    if (s.targetId !== e.id || s.kind !== "empower" || s.value < 1 || world.tick >= s.until) continue;
    if (!riders) riders = [];
    riders.push({ exec: s.exec, node: s.node });
    s.value--;
    // Used up: the status list drops it in its next pass.
    if (s.value < 1) s.until = world.tick;
  }
  return riders;
}

/**
 * Every unit whose attack is ready and whose target stands in range attacks. A melee hit is queued for this
 * tick; a ranged attack becomes a projectile. The damage amount is fixed at launch; mitigation applies on impact.
 * Decision: a basic attack reads the attacker's stats when it is launched.
 */
export function fireAttacks(ctx: MatchContext, world: World): void {
  const droneOnStructure = ctx.rules.waves.droneStructureDamageFactor;
  const droneOnOperative = ctx.rules.waves.droneOperativeDamageFactor ?? 1;
  const list = world.entities;
  const n = list.length;
  for (let i = 0; i < n; i++) {
    const e = list[i];
    if (!e.alive || e.atkDamage <= 0) continue;
    if (e.kind === "operative") {
      if (!swingReleases(world, e, cannotAttack(e, world.tick))) continue;
    } else if (e.targetId === 0 || world.tick < e.atkReadyTick || cannotAttack(e, world.tick)) continue;
    const t = getEntity(world, e.targetId);
    // An Operative's started attack is released wherever its target has gone (swing.ts).
    if (!t || !isAttackable(t) || (e.kind !== "operative" && !inAttackRange(e, t))) continue;
    let forced: ReturnType<typeof forcedControl> = null;
    if (e.kind === "operative" && t.team === e.team) {
      if (!(t.kind === "drone" && e.allowOwn)) {
        forced = forcedControl(world, e);
        if (!forced || forced.kind !== "forced_attack" || forced.sourceId !== t.id) continue;
      }
    }
    e.atkReadyTick = world.tick + e.atkCooldown;
    if (e.stealth > 0 || e.disguise !== "") breakStealth({ ctx, world }, e, "act");
    // An Operative that attacks stays visible through cover for a while (spec v3 section 7, concealment).
    if (e.kind === "operative") e.exposedUntil = world.tick + ctx.rules.revealAfterActTicks;
    const fdx = t.x - e.x;
    const fdy = t.y - e.y;
    const fd = Math.sqrt(fdx * fdx + fdy * fdy);
    if (fd > 1e-6) {
      e.facingX = fdx / fd;
      e.facingY = fdy / fd;
    }
    if (e.kind === "structure" && t.kind === "drone" && ctx.rules.waves.loneStructureCooldownFactor !== 1 && standsAlone(ctx, world, e)) {
      e.atkReadyTick = world.tick + Math.max(1, Math.round(e.atkCooldown * ctx.rules.waves.loneStructureCooldownFactor));
    }
    const riders = e.kind === "operative" && t.team !== e.team ? takeRiders(world, e) : undefined;
    const extraTargets = e.kind === "operative" && t.team !== e.team ? splitVolleyTargets({ ctx, world }, e, t, riders) : undefined;
    emitAttack(world, e, t, extraTargets);
    // Summons are Program effects: they deal Program structure damage (structureDamageFactor) to structures
    // and take 2x damage from defensive structures so renewable summons cannot tank Relays cheaply.
    let atkAmount =
      e.kind === "drone" && t.kind === "structure"
        ? e.atkDamage * (e.isSummon ? ctx.rules.programs.structureDamageFactor : droneOnStructure)
        : e.atkDamage;
    if (e.kind === "structure" && t.isSummon) atkAmount *= 2;
    // Wave rule `droneOperativeDamageFactor`: what a lane Drone's attack does to an Operative.
    if (e.kind === "drone" && !e.isSummon && t.kind === "operative") atkAmount *= droneOnOperative;
    // Deterministic cadence critical strike on Operative basic attacks against non-structures.
    let critical = false;
    if (e.kind === "operative" && t.kind !== "structure" && e.critChance > 0) {
      e.critAcc += e.critChance;
      if (e.critAcc >= 1 - 1e-9) {
        e.critAcc = Math.max(0, e.critAcc - 1);
        atkAmount *= ctx.rules.critMultiplier;
        critical = true;
      }
    }
    let attackerTeam = e.team;
    let attackerSeat = e.seat;
    let forcedRedirect = false;
    if (forced !== null) {
      attackerTeam = forced.casterTeam;
      attackerSeat = forced.casterSeat;
      forcedRedirect = true;
    } else if (e.kind === "neutral" && e.team !== TEAM_NEUTRAL) {
      const cmd = world.statuses.find((s) => s.kind === "commandeer" && s.targetId === e.id);
      if (cmd) {
        attackerTeam = cmd.exec.team;
        attackerSeat = cmd.exec.seat;
      }
    }
    const inst: DamageInstance = {
      targetId: t.id,
      // Wave rule `droneStructureDamageFactor`: what a Drone's attack does to a structure.
      amount: atkAmount,
      type: e.atkType,
      sourceKind: sourceKindOf(e),
      attackerId: e.id,
      attackerTeam,
      attackerSeat,
      programId: null,
      tick: world.tick,
      ...(forcedRedirect ? { forcedRedirect: true } : {}),
      ...(critical ? { critical } : {}),
    };
    if (riders) inst.riders = riders;
    if (e.projSpeed <= 0) {
      world.damageQueue.push(inst);
      splash(ctx, world, t, inst);
    } else {
      const p = addEntity(world, "projectile", "basic", forcedRedirect ? attackerTeam : e.team, e.x, e.y);
      p.radius = PROJECTILE_RADIUS;
      p.speed = e.projSpeed;
      p.targetId = t.id;
      p.srcId = e.id;
      p.payload = inst;
    }
  }
}

/** Wave rule `loneStructureCooldownFactor`: true if no living Drone of the structure's team is within the guard range. */
function standsAlone(ctx: MatchContext, world: World, s: Entity): boolean {
  const range = ctx.rules.waves.guardRange;
  const found = queryRadius(world.spatial, s.x, s.y, range + 1, world.queryScratch);
  for (let i = 0; i < found.length; i++) {
    const e = found[i];
    if (e.kind !== "drone" || !e.alive || e.removed || e.team !== s.team) continue;
    const dx = e.x - s.x;
    const dy = e.y - s.y;
    const reach = range + e.radius;
    if (dx * dx + dy * dy <= reach * reach) return false;
  }
  return true;
}

/**
 * Wave rule `structureSplashRadius`: a structure's shot that lands on a Drone also damages the other Drones of
 * that team within the radius (centre to edge), for a share of its damage. Off at radius 0.
 */
function splash(ctx: MatchContext, world: World, target: Entity, inst: DamageInstance): void {
  const radius = ctx.rules.waves.structureSplashRadius;
  if (radius <= 0 || inst.sourceKind !== "structure" || target.kind !== "drone") return;
  const found = queryRadius(world.spatial, target.x, target.y, radius + 1, world.queryScratch);
  const near: Entity[] = [];
  for (let i = 0; i < found.length; i++) {
    const e = found[i];
    if (e.kind !== "drone" || !e.alive || e.removed || e.team !== target.team || e.id === target.id) continue;
    const dx = e.x - target.x;
    const dy = e.y - target.y;
    const reach = radius + e.radius;
    if (dx * dx + dy * dy <= reach * reach) near.push(e);
  }
  near.sort((p, q) => p.id - q.id);
  for (const e of near) world.damageQueue.push({ ...inst, targetId: e.id, amount: inst.amount * ctx.rules.waves.structureSplashShare });
}

/**
 * Basic attacks are targeted, not projectiles (by decision): once released, a shot follows its target
 * until it hits. Distance, leaving attack range, sight, dashes, blinks and the attacker's death do not end it,
 * and nothing that treats projectiles applies to it (projectile barriers, Walls and Enclosures that stop shots,
 * sidestepping). Only the target ends it: its death or removal, or its being untargetable or in stasis when
 * the shot would move. The entity in flight is what the views show of the attack. Shots of Programs carry an
 * `obj`, are moved by programs/objects.ts and stay projectiles.
 */
export function moveProjectiles(ctx: MatchContext, world: World): void {
  const list = world.entities;
  for (let i = 0; i < list.length; i++) {
    const p = list[i];
    if (p.kind !== "projectile" || p.removed || p.obj !== null) continue;
    const t = getEntity(world, p.targetId);
    if (!t || !t.alive || t.removed || (t.prot & (PROT_UNTARGETABLE | PROT_STASIS)) !== 0) {
      p.removed = true;
      continue;
    }
    const dx = t.x - p.x;
    const dy = t.y - p.y;
    const d = Math.sqrt(dx * dx + dy * dy);
    const nx = d - t.radius <= p.speed ? t.x : p.x + (dx / d) * p.speed;
    const ny = d - t.radius <= p.speed ? t.y : p.y + (dy / d) * p.speed;
    if (d - t.radius <= p.speed) {
      p.x = t.x;
      p.y = t.y;
      p.removed = true;
      if (p.payload) {
        world.damageQueue.push(p.payload);
        splash(ctx, world, t, p.payload);
      }
    } else {
      p.x = nx;
      p.y = ny;
    }
  }
}
