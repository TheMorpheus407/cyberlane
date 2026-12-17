// Projectiles against the field objects that stop them: projectile barriers (def.projectile_block) and the
// Walls and Enclosures whose `stopsShots` property says so (programs/blocking.ts).
import type { Entity, World } from "../types.ts";
import { stopsTeam } from "./blocking.ts";

/** Damage a stopped projectile without a damage figure of its own (a utility shot) does to what stopped it. */
const UTILITY_SHOT_WEAR = 50;

function crosses(z: Entity, x0: number, y0: number, segX: number, segY: number, len2: number, projRadius: number): boolean {
  let t = len2 > 0 ? ((z.x - x0) * segX + (z.y - y0) * segY) / len2 : 0;
  t = Math.max(0, Math.min(1, t));
  const cx = x0 + segX * t - z.x;
  const cy = y0 + segY * t - z.y;
  const r = z.radius + projRadius;
  return cx * cx + cy * cy <= r * r;
}

/**
 * True when a field object stops a projectile of `projTeam` on the segment (x0,y0)->(x1,y1). A destructible
 * object is worn by `damage` and breaks at 0. `targetId` is the entity a homing projectile flies at: a shot
 * aimed at a wall segment reaches that segment instead of being swallowed by it.
 */
export function stopsProjectile(world: World, projTeam: number, targetId: number, x0: number, y0: number, x1: number, y1: number, projRadius: number, damage: number): boolean {
  const barriers = world.barriers;
  const walls = world.tempWalls;
  if (barriers.length === 0 && walls.length === 0) return false;
  const segX = x1 - x0;
  const segY = y1 - y0;
  const len2 = segX * segX + segY * segY;
  const wear = Math.max(1, damage > 0 ? damage : UTILITY_SHOT_WEAR);
  for (let i = 0; i < barriers.length; i++) {
    const z = barriers[i];
    if (z.removed || !z.alive || z.obj === null || z.obj.type !== "zone" || !stopsTeam(z.obj.stopsShots, z.team, projTeam)) continue;
    if (!crosses(z, x0, y0, segX, segY, len2, projRadius)) continue;
    if (z.obj.hp !== undefined && z.obj.hp > 0) {
      z.obj.hp -= wear;
      if (z.obj.hp <= 0) z.removed = true;
    }
    return true;
  }
  for (let i = 0; i < walls.length; i++) {
    const z = walls[i];
    if (z.removed || !z.alive || z.id === targetId || z.obj === null || z.obj.type !== "zone" || !stopsTeam(z.obj.stopsShots, z.team, projTeam)) continue;
    if (!crosses(z, x0, y0, segX, segY, len2, projRadius)) continue;
    // A destructible segment keeps its Integrity on the entity, where basic attacks reduce it too.
    if (z.maxHp > 0) {
      z.hp -= wear;
      if (z.hp <= 0) {
        z.alive = false;
        z.removed = true;
      }
    }
    return true;
  }
  return false;
}

/** True when a Wall or Enclosure segment stops the walking, dashing or pushed body of a unit of `team`. */
export function stopsBody(wall: Entity, team: number): boolean {
  return wall.obj !== null && wall.obj.type === "zone" && stopsTeam(wall.obj.stopsMove, wall.team, team);
}
