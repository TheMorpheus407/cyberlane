// Autonomous summon control (Wave 7): turrets (stationary attackers), pets (follow + attack), clones (illusions),
// and decoys (expiry + onDeath burst).
import type { MatchContext } from "../context.ts";
import { MAX_UNIT_RADIUS, run } from "../programs/api.ts";
import { childCtx } from "../programs/types.ts";
import type { Entity, World } from "../types.ts";
import { distSq, getEntity, inAttackRange } from "../world/entity.ts";
import { queryRadius } from "../world/spatial.ts";
import { steerTo, stopMoving } from "./movement.ts";
import { isEnemyTarget } from "./targeting.ts";

const ACQUIRE_RANGE = 8;
const FOLLOW_LEASH = 6;

function nearestEnemy(world: World, e: Entity, range: number): Entity | undefined {
  const found = queryRadius(world.spatial, e.x, e.y, range + MAX_UNIT_RADIUS, world.queryScratch);
  let best: Entity | undefined;
  let bestD2 = Infinity;
  for (let i = 0; i < found.length; i++) {
    const t = found[i];
    if (!isEnemyTarget(e, t)) continue;
    const reach = range + t.radius;
    const d2 = distSq(e, t);
    if (d2 > reach * reach) continue;
    if (d2 < bestD2 || (d2 === bestD2 && best !== undefined && t.id < best.id)) {
      best = t;
      bestD2 = d2;
    }
  }
  return best;
}

/** Updates every live Program summon (turret, pet, clone, decoy) once per tick. */
export function updateSummons(ctx: MatchContext, world: World): void {
  const list = world.entities;
  const rt = { ctx, world };
  for (let i = 0; i < list.length; i++) {
    const e = list[i];
    if (!e.isSummon || !e.alive || e.removed || e.obj === null || e.obj.type !== "summon") continue;
    const obj = e.obj;
    if (world.tick >= obj.until) {
      if (obj.role === "decoy" || obj.role === "clone") {
        const node = obj.exec.prog.nodes[obj.node];
        const c = childCtx(obj.c);
        c.x = e.x;
        c.y = e.y;
        c.targetId = 0;
        run(rt, obj.exec, node, "onDeath", c);
      }
      e.alive = false;
      e.removed = true;
      continue;
    }
    if (obj.role === "decoy") continue;
    const owner = getEntity(world, e.srcId);
    if (obj.role === "turret") {
      let t = getEntity(world, e.targetId);
      if (!t || !isEnemyTarget(e, t) || !inAttackRange(e, t)) t = nearestEnemy(world, e, e.atkRange);
      e.targetId = t ? t.id : 0;
      continue;
    }
    // Mobile combat summons (pet, clone): prefer owner's current enemy target if close, else nearest enemy.
    let t: Entity | undefined;
    if (owner && owner.alive && owner.targetId !== 0) {
      const ot = getEntity(world, owner.targetId);
      if (ot && isEnemyTarget(e, ot) && distSq(e, ot) <= (ACQUIRE_RANGE + 2) * (ACQUIRE_RANGE + 2)) t = ot;
    }
    if (!t) {
      const cur = getEntity(world, e.targetId);
      if (cur && isEnemyTarget(e, cur) && distSq(e, cur) <= (ACQUIRE_RANGE + 2) * (ACQUIRE_RANGE + 2)) t = cur;
      else t = nearestEnemy(world, e, ACQUIRE_RANGE);
    }
    e.targetId = t ? t.id : 0;
    if (t) {
      if (inAttackRange(e, t)) stopMoving(e);
      else steerTo(e, t.x, t.y);
    } else if (owner && owner.alive) {
      if (distSq(e, owner) > FOLLOW_LEASH * FOLLOW_LEASH) steerTo(e, owner.x, owner.y);
      else if (distSq(e, owner) < 2.2 * 2.2) stopMoving(e);
    }
  }
}
