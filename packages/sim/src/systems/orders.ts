// Standing orders of Operatives. A move order walks a route; an attack order closes in and keeps attacking
// until the target stops being a legal target.
//
// An Operative without an order stands guard (it attacks by itself when it merely stands; only the stop key
// ends that). The rule, chosen after the standard of the genre (an idle hero attacks by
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
import type { MatchContext } from "../context.ts";
import type { Entity, Player, World } from "../types.ts";
import { CC_FORCED, CC_TAUNT, ORDER_ATTACK, ORDER_MOVE, ORDER_NONE, TEAM_NEUTRAL } from "../types.ts";
import { forcedControl } from "../programs/status.ts";
import { getEntity, inAttackRange, seenByTeam } from "../world/entity.ts";
import { queryRadius } from "../world/spatial.ts";
import { isMoving, setGoal, stopMoving } from "./movement.ts";
import { swingOf } from "./swing.ts";
import { attackBlockReason, isAttackable } from "./targeting.ts";

/** Ticks between two route plans while chasing a moving target. */
const CHASE_REPLAN = 6;
/** Metres the target must have moved before the chase route is planned again. */
const CHASE_TOLERANCE = 0.75;

/** Metres beyond the leash at which a standing Operative was moved by something else and its place is noted anew. */
const GUARD_SLACK = 1;

/** A new route is planned only when the target has moved noticeably since the last plan. */
function movedSince(e: Entity, target: Entity): boolean {
  const dx = target.x - e.chaseX;
  const dy = target.y - e.chaseY;
  return dx * dx + dy * dy > CHASE_TOLERANCE * CHASE_TOLERANCE;
}

export function clearOrder(e: Entity): void {
  e.order = ORDER_NONE;
  e.targetId = 0;
  e.allowOwn = false;
  e.amActive = false;
  e.keepAttacking = false;
  e.selfTarget = false;
  e.guardPlaced = false;
  e.swingTarget = 0;
  stopMoving(e);
}

/**
 * Starts attacking `target` (it must be a legal target); the chase route is planned in the next decision step.
 * `self` says that the Operative took the target by itself.
 */
export function startAttack(e: Entity, target: Entity, allowOwn: boolean, self = false): void {
  e.order = ORDER_ATTACK;
  e.targetId = target.id;
  e.allowOwn = allowOwn;
  e.selfTarget = self;
  e.chaseTick = 0;
  // Forces a fresh route to the new target.
  e.chaseX = -1e9;
  e.chaseY = -1e9;
}

/** Metres beyond attack range searched for candidates; covers the largest body radius (structures). */
const ACQUIRE_MARGIN = 3;

/**
 * The target an attack-move takes, or undefined: among the enemy units and neutrals the team sees that are in
 * attack range (centre to edge), the one nearest to the reference point; structures only if no unit qualifies.
 * Ties go to the lower id. Rule decision (M3 merge): this is the client's M2 attack-move rule moved into the core.
 * Standing guard asks without neutrals.
 */
export function acquireTarget(world: World, e: Entity, refX: number, refY: number, neutrals = true): Entity | undefined {
  const found = queryRadius(world.spatial, e.x, e.y, e.atkRange + ACQUIRE_MARGIN, world.queryScratch);
  let best: Entity | undefined;
  let bestRank = 0;
  let bestD = 0;
  for (let i = 0; i < found.length; i++) {
    const t = found[i];
    // Sensors are shot only on an explicit attack command.
    if (t.team === e.team || t.kind === "sensor" || !isAttackable(t) || !seenByTeam(t, e.team) || !inAttackRange(e, t)) continue;
    if (!neutrals && t.team === TEAM_NEUTRAL) continue;
    const rank = t.kind === "structure" ? 1 : 0;
    const dx = t.x - refX;
    const dy = t.y - refY;
    const d = dx * dx + dy * dy;
    if (!best || rank < bestRank || (rank === bestRank && (d < bestD || (d === bestD && t.id < best.id)))) {
      best = t;
      bestRank = rank;
      bestD = d;
    }
  }
  found.length = 0;
  return best;
}

/**
 * `attacker` damaged the Operative `victim`: it is the unit the victim answers for `answerSeconds`. A Drone or
 * a neutral does not take the place of an enemy Operative that is still being answered. Hits in the pause after a
 * gap closer of its own are not noted.
 */
export function noteAttacker(ctx: MatchContext, world: World, victim: Entity, attacker: Entity): void {
  if (ctx.rules.guard.leash <= 0 || world.tick < victim.guardTick) return;
  if (attacker.team === victim.team || (attacker.kind !== "operative" && attacker.kind !== "drone" && attacker.kind !== "neutral")) return;
  if (attacker.kind !== "operative" && victim.aggroId !== attacker.id && world.tick < victim.aggroUntil) {
    const held = getEntity(world, victim.aggroId);
    if (held && held.alive && held.kind === "operative") return;
  }
  victim.aggroId = attacker.id;
  victim.aggroUntil = world.tick + ctx.rules.guard.answerTicks;
}

/**
 * The unit that damaged the Operative and that it may answer: still a legal target in sight, and in attack range
 * from some point within the leash of (fromX, fromY).
 */
function attackerToAnswer(ctx: MatchContext, world: World, e: Entity, fromX: number, fromY: number): Entity | undefined {
  const leash = ctx.rules.guard.leash;
  if (leash <= 0 || e.aggroId === 0 || world.tick >= e.aggroUntil) return undefined;
  const t = getEntity(world, e.aggroId);
  if (!t || t.team === e.team || attackBlockReason(e, t, false) !== null) return undefined;
  const dx = t.x - fromX;
  const dy = t.y - fromY;
  const reach = leash + e.atkRange + t.radius;
  return dx * dx + dy * dy <= reach * reach ? t : undefined;
}

/** True while an Operative takes nothing by itself although it has no order: channelling or hidden. */
function quiet(player: Player, e: Entity): boolean {
  return player.channel !== null || e.stealth > 0 || e.disguise !== "";
}

/**
 * The target an Operative takes by itself, in the order given at the head of this file. `answer` is the attacker
 * it may answer, if any; `neutrals` says whether neutrals in range are taken (attack mode) or left alone (guard).
 */
function takeByItself(world: World, e: Entity, answer: Entity | undefined, neutrals: boolean): Entity | undefined {
  if (answer && answer.kind === "operative") return answer;
  const near = acquireTarget(world, e, e.x, e.y, neutrals);
  if (near && near.kind !== "structure") return near;
  return answer ?? near;
}

/** Ends an attack on a target the Operative took by itself; it stays where it is and its place stays what it was. */
function letGo(e: Entity): void {
  if (e.aggroId === e.targetId) e.aggroId = 0;
  e.order = ORDER_NONE;
  e.targetId = 0;
  e.allowOwn = false;
  e.selfTarget = false;
  e.swingTarget = 0;
  stopMoving(e);
}

/**
 * True while a target out of attack range may still be followed on guard: another step keeps the Operative within
 * the leash from its place, and the target can be had in range without leaving that circle.
 */
function withinLeash(ctx: MatchContext, e: Entity, target: Entity): boolean {
  const leash = ctx.rules.guard.leash;
  const dx = e.x - e.guardX;
  const dy = e.y - e.guardY;
  const room = Math.max(0, leash - e.speed);
  if (dx * dx + dy * dy >= room * room) return false;
  const tx = target.x - e.guardX;
  const ty = target.y - e.guardY;
  const reach = leash + e.atkRange + target.radius;
  return tx * tx + ty * ty <= reach * reach;
}

/** Standing guard: an Operative without an order (see the head of this file). */
function guardStep(ctx: MatchContext, world: World, player: Player, e: Entity): void {
  const leash = ctx.rules.guard.leash;
  if (leash <= 0) return;
  // In a dash or a push it is not standing anywhere yet.
  if (e.dispTicks > 0) return;
  const dx = e.x - e.guardX;
  const dy = e.y - e.guardY;
  const far = leash + GUARD_SLACK;
  if (!e.guardPlaced || dx * dx + dy * dy > far * far) {
    e.guardPlaced = true;
    e.guardX = e.x;
    e.guardY = e.y;
  }
  if (e.hold || world.tick < e.guardTick || quiet(player, e)) return;
  const t = takeByItself(world, e, attackerToAnswer(ctx, world, e, e.guardX, e.guardY), false);
  if (t) startAttack(e, t, false, true);
}

/**
 * Attack mode without a target: take one that is in range or answer an attacker, else walk on to the
 * attack-move's point, else stand where the Operative is and wait for the next enemy in range
 * (whoever was attacking keeps attacking). Only another order ends attack mode.
 */
function attackMoveStep(ctx: MatchContext, world: World, player: Player, e: Entity): void {
  const t = takeByItself(world, e, quiet(player, e) ? undefined : attackerToAnswer(ctx, world, e, e.x, e.y), true);
  if (t) {
    startAttack(e, t, false, true);
    stopMoving(e);
    return;
  }
  if (e.order !== ORDER_MOVE || !isMoving(e)) {
    const dx = e.amX - e.x;
    const dy = e.amY - e.y;
    if (e.order === ORDER_MOVE || dx * dx + dy * dy <= ARRIVED * ARRIVED || !setGoal(ctx, world, e, e.amX, e.amY)) {
      // Arrived (the route ended) or no route: it stands here; a push moves the place it stands at.
      e.order = ORDER_NONE;
      e.targetId = 0;
      e.amX = e.x;
      e.amY = e.y;
      stopMoving(e);
      return;
    }
    e.order = ORDER_MOVE;
    e.targetId = 0;
    e.allowOwn = false;
  }
}

/** An attack-move whose route ends this close to its point counts as arrived. */
const ARRIVED = 0.5;

export function updateOperatives(ctx: MatchContext, world: World): void {
  for (const player of world.players) {
    const e = getEntity(world, player.entityId) as Entity;
    if (!e.alive) continue;
    // Taunt forces the Operative to target and basic-attack the taunter; charm and fear suppress manual orders.
    if ((e.cc & CC_FORCED) !== 0) {
      const fc = forcedControl(world, e);
      if (fc && (fc.kind === "taunt" || fc.kind === "forced_attack") && (e.cc & CC_TAUNT) !== 0) {
        const src = getEntity(world, fc.sourceId);
        if (src && isAttackable(src) && (src.team === e.team) === (fc.kind === "forced_attack")) {
          e.order = ORDER_ATTACK;
          e.targetId = src.id;
          e.allowOwn = false;
          e.selfTarget = false;
          stopMoving(e);
        } else clearOrder(e);
      } else {
        stopMoving(e);
      }
      continue;
    }
    if (e.order === ORDER_ATTACK) {
      // A started attack is carried out: the Operative stands for it, wherever its target goes (swing.ts).
      if (swingOf(world, e)) {
        stopMoving(e);
        continue;
      }
      const t = getEntity(world, e.targetId);
      if (attackBlockReason(e, t, e.allowOwn) !== null) {
        // The target is gone: attack mode goes on. An attack order with `keep` becomes an attack-move to where it
        // stands; without it (a script picking every target itself) the order ends.
        if (!e.amActive && !e.keepAttacking) {
          // A target taken on guard: the guard goes on from the same place.
          if (e.selfTarget) letGo(e);
          else clearOrder(e);
          continue;
        }
        if (!e.amActive) {
          e.amActive = true;
          e.amX = e.x;
          e.amY = e.y;
        }
        e.order = ORDER_NONE;
        e.targetId = 0;
        e.allowOwn = false;
        e.selfTarget = false;
        stopMoving(e);
        attackMoveStep(ctx, world, player, e);
        continue;
      }
      let target = t as Entity;
      // On guard (not in attack mode) the Operative is tied to its place.
      const guarding = e.selfTarget && !e.amActive;
      if (e.selfTarget && target.kind !== "operative" && !quiet(player, e)) {
        // An enemy Operative that damages it comes before a unit it took by itself.
        const a = guarding ? attackerToAnswer(ctx, world, e, e.guardX, e.guardY) : attackerToAnswer(ctx, world, e, e.x, e.y);
        if (a && a.kind === "operative") {
          startAttack(e, a, false, true);
          target = a;
        }
      }
      if (inAttackRange(e, target)) {
        stopMoving(e);
      } else if (guarding && !withinLeash(ctx, e, target)) {
        letGo(e);
      } else if (!isMoving(e) || (world.tick >= e.chaseTick && movedSince(e, target))) {
        e.chaseTick = world.tick + CHASE_REPLAN;
        e.chaseX = target.x;
        e.chaseY = target.y;
        if (!setGoal(ctx, world, e, target.x, target.y)) {
          if (guarding) letGo(e);
          else clearOrder(e);
        }
      }
    } else if (e.amActive) {
      attackMoveStep(ctx, world, player, e);
    } else if (e.order === ORDER_MOVE) {
      // The walk has ended: the Operative stands here from now on.
      if (!isMoving(e)) {
        e.order = ORDER_NONE;
        e.guardPlaced = false;
      }
    } else {
      guardStep(ctx, world, player, e);
    }
  }
}
