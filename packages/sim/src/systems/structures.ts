// Structures: order of vulnerability, the Gate cycle, the Core's fire rate, and the target rule of towers.
import type { MatchContext } from "../context.ts";
import { TIER } from "../context.ts";
import type { Entity, World } from "../types.ts";
import { distSq, getEntity, inAttackRange } from "../world/entity.ts";
import { queryRadius } from "../world/spatial.ts";
import { emitStructureChange } from "./events.ts";
import { isEnemyTarget } from "./targeting.ts";

const MAX_TARGET_RADIUS = 1;

/**
 * Brings downed Gates back, then recomputes which structures may be damaged:
 * - a Node or Gate once every structure before it on its lane is down;
 * - the Core while at least one Gate of its team is down.
 * Also sets the Core's attack interval: slower while all of its team's Gates are down.
 */
export function updateStructureState(ctx: MatchContext, world: World): void {
  const rules = ctx.rules;
  const list = world.structures;
  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (!s.alive && s.restoreTick >= 0 && world.tick >= s.restoreTick) {
      s.alive = true;
      s.hp = s.maxHp * rules.gate.returnFraction;
      s.restoreTick = -1;
      s.atkReadyTick = world.tick + s.atkCooldown;
      world.events.push({
        type: "structure",
        tick: world.tick,
        structureId: s.id,
        mapId: ctx.map.structures[i].id,
        change: "restored",
        byTeam: -1,
      });
      emitStructureChange(world, s, "restored");
    }
  }
  for (const s of list) {
    if (!s.alive) {
      s.vulnerable = false;
      continue;
    }
    if (s.tier === TIER.core) {
      let gates = 0;
      let gatesDown = 0;
      for (const o of list) {
        if (o.team === s.team && o.tier === TIER.gate) {
          gates++;
          if (!o.alive) gatesDown++;
        }
      }
      s.vulnerable = gatesDown > 0;
      // Decision: "both Gates down" needs two Gates; with a single Gate (Backstreet) the Core keeps its rate.
      const slowed = gates >= 2 && gatesDown === gates;
      const base = rules.structures.core.attack.cooldown;
      s.atkCooldown = slowed ? Math.round(base / rules.coreAllGatesDownRateFactor) : base;
    } else {
      let open = true;
      for (const o of list) {
        if (o.team === s.team && o.lane === s.lane && o.tier < s.tier && o.alive) open = false;
      }
      s.vulnerable = open;
    }
  }
}

function validTowerTarget(s: Entity, t: Entity | undefined): t is Entity {
  return t !== undefined && (t.kind === "drone" || t.kind === "operative") && isEnemyTarget(s, t) && inAttackRange(s, t);
}

function nearest(world: World, s: Entity, kind: "drone" | "operative"): Entity | undefined {
  const found = queryRadius(world.spatial, s.x, s.y, s.atkRange + MAX_TARGET_RADIUS, world.queryScratch);
  let best: Entity | undefined;
  let bestD = 0;
  for (let i = 0; i < found.length; i++) {
    const t = found[i];
    if (t.kind !== kind || !validTowerTarget(s, t)) continue;
    const d2 = distSq(s, t);
    if (!best || d2 < bestD || (d2 === bestD && t.id < best.id)) {
      best = t;
      bestD = d2;
    }
  }
  return best;
}

/**
 * Towers prefer Drones. An enemy Operative that damages an allied Operative while standing in range draws the
 * tower's fire (aggroId, set in the damage step) until it dies, leaves the range or drops out of sight.
 */
export function updateStructureTargets(_ctx: MatchContext, world: World): void {
  for (const s of world.structures) {
    if (!s.alive) {
      s.targetId = 0;
      s.aggroId = 0;
      continue;
    }
    const aggro = getEntity(world, s.aggroId);
    if (validTowerTarget(s, aggro)) {
      s.targetId = aggro.id;
      continue;
    }
    s.aggroId = 0;
    let t = getEntity(world, s.targetId);
    if (!validTowerTarget(s, t)) t = undefined;
    if (!t || t.kind === "operative") t = nearest(world, s, "drone") ?? t ?? nearest(world, s, "operative");
    s.targetId = t ? t.id : 0;
  }
}

/** Called for every damage instance an Operative deals to an enemy Operative. */
export function noteOperativeAggression(world: World, attacker: Entity, victim: Entity): void {
  for (const s of world.structures) {
    if (s.alive && s.team === victim.team && attacker.alive && inAttackRange(s, attacker)) s.aggroId = attacker.id;
  }
}
