// Projectiles against the field objects that stop them: projectile barriers (def.projectile_block) and the
// Walls and Enclosures whose `stopsShots` property says so (programs/blocking.ts).
#include "sim/programs/interception.h"

#include "sim/programs/blocking.h"
#include "sim/types.h"

namespace cl::sim {

static bool crosses(base::Ref<Entity> z, double x0, double y0, double segX, double segY, double len2, double projRadius);

/** Damage a stopped projectile without a damage figure of its own (a utility shot) does to what stopped it. */
constexpr double UTILITY_SHOT_WEAR = 50;

static bool crosses(base::Ref<Entity> z, double x0, double y0, double segX, double segY, double len2, double projRadius) {
  double t = len2 > 0 ? ((z->x - x0) * segX + (z->y - y0) * segY) / len2 : 0;
  t = base::max(0, base::min(1, t));
  const double cx = x0 + segX * t - z->x;
  const double cy = y0 + segY * t - z->y;
  const double r = z->radius + projRadius;
  return cx * cx + cy * cy <= r * r;
}

/**
 * True when a field object stops a projectile of `projTeam` on the segment (x0,y0)->(x1,y1). A destructible
 * object is worn by `damage` and breaks at 0. `targetId` is the entity a homing projectile flies at: a shot
 * aimed at a wall segment reaches that segment instead of being swallowed by it.
 */
bool stopsProjectile(base::Ref<World> world, double projTeam, double targetId, double x0, double y0, double x1, double y1, double projRadius,
                     double damage) {
  const base::Array<base::Ref<Entity>> barriers = world->barriers;
  const base::Array<base::Ref<Entity>> walls = world->tempWalls;
  if (barriers.length() == 0 && walls.length() == 0) return false;
  const double segX = x1 - x0;
  const double segY = y1 - y0;
  const double len2 = segX * segX + segY * segY;
  const double wear = base::max(1, damage > 0 ? damage : UTILITY_SHOT_WEAR);
  for (double i = 0; i < barriers.length(); i++) {
    const base::Ref<Entity> z = barriers[i];
    if (z->removed || !z->alive || z->obj == base::none || !z->obj->is<ZoneObject>() ||
        !stopsTeam(z->obj->as<ZoneObject>()->stopsShots, z->team, projTeam))
      continue;
    if (!crosses(z, x0, y0, segX, segY, len2, projRadius)) continue;
    const auto zone = z->obj->as<ZoneObject>();
    if (zone->hp.has() && *zone->hp > 0) {
      zone->hp = *zone->hp - wear;
      if (*zone->hp <= 0) z->removed = true;
    }
    return true;
  }
  for (double i = 0; i < walls.length(); i++) {
    const base::Ref<Entity> z = walls[i];
    if (z->removed || !z->alive || z->id == targetId || z->obj == base::none || !z->obj->is<ZoneObject>() ||
        !stopsTeam(z->obj->as<ZoneObject>()->stopsShots, z->team, projTeam))
      continue;
    if (!crosses(z, x0, y0, segX, segY, len2, projRadius)) continue;
    // A destructible segment keeps its Integrity on the entity, where basic attacks reduce it too.
    if (z->maxHp > 0) {
      z->hp -= wear;
      if (z->hp <= 0) {
        z->alive = false;
        z->removed = true;
      }
    }
    return true;
  }
  return false;
}

/** True when a Wall or Enclosure segment stops the walking, dashing or pushed body of a unit of `team`. */
bool stopsBody(base::Ref<Entity> wall, double team) {
  return wall->obj != base::none && wall->obj->is<ZoneObject>() && stopsTeam(wall->obj->as<ZoneObject>()->stopsMove, wall->team, team);
}

}  // namespace cl::sim
