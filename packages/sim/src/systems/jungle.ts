// Jungle: camps of neutrals that stand, hit back, pay Credits and return after a while, and the neutral Wrecker,
// which behaves like a camp of one with its own target rule. What the camps' buffs, the Relay and the Wrecker do
// is in systems/objectives.ts (M5).
import type { MatchContext } from "../context.ts";
import { flushDirty, forcedControl, removeStatuses } from "../programs/status.ts";
import type { Entity, World } from "../types.ts";
import { CC_FORCED, CC_TAUNT, ORDER_ATTACK, TEAM_NEUTRAL } from "../types.ts";
import { distSq, getEntity, inAttackRange } from "../world/entity.ts";
import { queryRadius } from "../world/spatial.ts";
import { isMoving, setGoal, steerTo, stopMoving } from "./movement.ts";
import { dropPickup, noteWreckerHit, wreckerTarget } from "./objectives.ts";
import { isAttackable, isEnemyTarget } from "./targeting.ts";

const HOME_TOLERANCE = 0.3;

export function updateCamps(_ctx: MatchContext, world: World): void {
  for (const camp of world.camps) {
    if (camp.respawnTick < 0 || world.tick < camp.respawnTick) continue;
    camp.respawnTick = -1;
    for (const id of camp.members) {
      const e = getEntity(world, id) as Entity;
      e.alive = true;
      e.team = TEAM_NEUTRAL;
      e.hp = e.maxHp;
      e.x = e.homeX;
      e.y = e.homeY;
      e.prevX = e.x;
      e.prevY = e.y;
      e.targetId = 0;
      e.killer = null;
      stopMoving(e);
    }
  }
}

/** Finds the nearest visible enemy Operative or Drone within `leash` of the monster's home post (Operatives preferred). */
function acquireCommandedTarget(world: World, e: Entity, leash: number): Entity | undefined {
  const leash2 = leash * leash;
  const found = queryRadius(world.spatial, e.homeX, e.homeY, leash + 3, world.queryScratch);
  let best: Entity | undefined;
  let bestRank = 99;
  let bestD = Infinity;
  for (let i = 0; i < found.length; i++) {
    const u = found[i];
    if ((u.kind !== "operative" && u.kind !== "drone") || !isEnemyTarget(e, u)) continue;
    const hdx = u.x - e.homeX;
    const hdy = u.y - e.homeY;
    if (hdx * hdx + hdy * hdy > leash2) continue;
    const rank = u.kind === "operative" ? 0 : 1;
    const d2 = distSq(e, u);
    if (!best || rank < bestRank || (rank === bestRank && (d2 < bestD || (d2 === bestD && u.id < best.id)))) {
      best = u;
      bestRank = rank;
      bestD = d2;
    }
  }
  return best;
}

/** Neutrals attack whoever hit their camp, as long as that unit stays within the leash around their post. */
export function updateNeutrals(ctx: MatchContext, world: World): void {
  const rules = ctx.rules.camps;
  const list = world.entities;
  for (let i = 0; i < list.length; i++) {
    const e = list[i];
    if (e.kind !== "neutral" || !e.alive || e.inert) continue;
    const wrecker = e.id === world.wrecker.entityId;
    const leash = wrecker ? ctx.rules.wrecker.leash : rules.leash;
    const leash2 = leash * leash;
    // Camp monsters under forced movement (taunt/charm/fear): respect the CC within the camp leash.
    if (!wrecker && (e.cc & CC_FORCED) !== 0) {
      const fc = forcedControl(world, e);
      if (fc && fc.kind === "taunt" && (e.cc & CC_TAUNT) !== 0) {
        const src = getEntity(world, fc.sourceId);
        const hdx = src ? src.x - e.homeX : Infinity;
        const hdy = src ? src.y - e.homeY : Infinity;
        e.targetId = src && isAttackable(src) && hdx * hdx + hdy * hdy <= leash2 ? src.id : 0;
      } else {
        e.targetId = 0;
      }
      stopMoving(e);
      continue;
    }
    let t = getEntity(world, e.targetId);
    if (e.team !== TEAM_NEUTRAL) {
      const effect = world.statuses.find((s) => s.kind === "commandeer" && s.targetId === e.id);
      const controller = effect ? getEntity(world, effect.exec.ownerId) : undefined;
      if (!effect || !controller || !controller.alive) {
        // Commander died or status vanished: immediately return camp monster to neutral.
        removeStatuses({ ctx, world }, (s) => s.targetId === e.id && s.kind === "commandeer");
        flushDirty({ ctx, world });
        t = undefined;
      } else {
        const explicit = controller.order === ORDER_ATTACK ? getEntity(world, controller.targetId) : undefined;
        const ownCampMate = explicit !== undefined && explicit.kind === "neutral" && explicit.campId >= 0 && explicit.campId === e.campId;
        if (explicit && !ownCampMate && isEnemyTarget(e, explicit)) {
          const edx = explicit.x - e.homeX;
          const edy = explicit.y - e.homeY;
          t = edx * edx + edy * edy <= leash2 ? explicit : undefined;
        } else {
          t = undefined;
        }
        if (!t) t = acquireCommandedTarget(world, e, leash);
      }
    }
    if (t) {
      const dx = t.x - e.homeX;
      const dy = t.y - e.homeY;
      if (!t.alive || t.removed || dx * dx + dy * dy > leash2) t = undefined;
    }
    // The Wrecker shares its fire among those who fight it (objectives.ts, wreckerTarget).
    if (wrecker) t = wreckerTarget(ctx, world, e, t);
    e.targetId = t ? t.id : 0;
    if (t) {
      if (inAttackRange(e, t)) stopMoving(e);
      else steerTo(e, t.x, t.y);
      continue;
    }
    // No target: walk back to the post and recover.
    const dx = e.homeX - e.x;
    const dy = e.homeY - e.y;
    if (dx * dx + dy * dy > HOME_TOLERANCE * HOME_TOLERANCE) {
      if (!isMoving(e) || e.goalX !== e.homeX || e.goalY !== e.homeY) {
        if (setGoal(ctx, world, e, e.homeX, e.homeY)) {
          e.goalX = e.homeX;
          e.goalY = e.homeY;
        } else {
          steerTo(e, e.homeX, e.homeY);
        }
      }
    } else {
      stopMoving(e);
    }
    const regen = wrecker ? ctx.rules.wrecker.resetRegenPerTick : rules.resetRegenPerTick;
    if (e.team === TEAM_NEUTRAL && e.hp < e.maxHp) e.hp = Math.min(e.maxHp, e.hp + e.maxHp * regen);
  }
}

/** Every living neutral member of the camp turns on the attacker, unless it is already fighting someone. */
export function noteCampAttacked(world: World, victim: Entity, attacker: Entity): void {
  if (attacker.team === TEAM_NEUTRAL || victim.team !== TEAM_NEUTRAL) return;
  if (victim.campId < 0) {
    noteWreckerHit(world, victim, attacker);
    return;
  }
  for (const id of world.camps[victim.campId].members) {
    const m = getEntity(world, id);
    if (m && m.alive && m.team === TEAM_NEUTRAL && m.targetId === 0) m.targetId = attacker.id;
  }
}

/**
 * Bookkeeping after a camp member died: when the last one is gone the respawn timer starts and the camp's buff
 * falls as a pickup at the camp's post. Decision: at the post, not into the killer's hands, so that it can be
 * taken by whoever gets there first.
 */
export function noteNeutralDeath(ctx: MatchContext, world: World, victim: Entity, killerSeat: number): void {
  if (victim.campId < 0) return;
  const camp = world.camps[victim.campId];
  for (const id of camp.members) {
    const m = getEntity(world, id);
    if (m && m.alive) return;
  }
  const def = ctx.map.camps[camp.def];
  camp.respawnTick = world.tick + (ctx.rules.camps.types[def.type]?.respawn ?? ctx.rules.camps.respawn);
  world.events.push({ type: "camp", tick: world.tick, camp: camp.def, seat: killerSeat });
  if (def.buff !== null) dropPickup(ctx, world, def.buff, def.x, def.y, 0, killerSeat >= 0 ? world.players[killerSeat].team : -1);
}
