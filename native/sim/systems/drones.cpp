// Drones: waves on a schedule, target choice, and walking the lane route.
#include "sim/systems/drones.h"
#include "sim/programs/statusHooks.h"
#include "sim/systems/droneAggro.h"
#include "sim/systems/events.h"
#include "sim/systems/movement.h"
#include "sim/systems/targeting.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"
#include "sim/world/spatial.h"

namespace cl::sim {

static double targetClass(base::Ref<Entity> d, base::Ref<Entity> t);
static base::Opt<base::Ref<Entity>> acquire(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> d);
static double legAhead(base::Array<double> route, double from, double x, double y);
static void followRoute(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> d);
static base::Ref<Entity> spawnDrone(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, double lane, DroneType type, double slot);
static double routeLength(base::Array<double> route);

/** Ticks between two looks for a (better) target. */
constexpr double THINK_INTERVAL = 9;
/** A Drone gives up a target that gets this much further away than its acquisition range. */
constexpr double LEASH_EXTRA = 4;
/** Distance at which a route point counts as reached. */
constexpr double ARRIVE = 1.5;
constexpr double FORMATION_SPACING = 1.1;
constexpr double MAX_TARGET_RADIUS = 3;

// Lower is better. Decision: ordinary Drones fight Drones first, then structures, then Operatives, so that a wave
// that reaches a tower works on the tower instead of chasing players. Siege Drones put structures first.
static double targetClass(base::Ref<Entity> d, base::Ref<Entity> t) {
  if (t->kind == EntityKind::structure) return d->prefersStructures ? 0 : 2;
  if (t->kind == EntityKind::drone) return 1;
  return 3;
}

static base::Opt<base::Ref<Entity>> acquire(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> d) {
  const double range = ctx->rules->drones->acquisition;
  const auto found = queryRadius(world->spatial, d->x, d->y, range + MAX_TARGET_RADIUS, world->queryScratch);
  base::Opt<base::Ref<Entity>> best = base::none;
  double bestClass = 0;
  double bestD = 0;
  for (double i = 0; i < found.length(); i++) {
    const auto t = found[i];
    if (!isEnemyTarget(d, t)) continue;
    const double reach = range + t->radius;
    const double d2 = distSq(d, t);
    if (d2 > reach * reach) continue;
    const double cls = targetClass(d, t);
    if (!best || cls < bestClass || (cls == bestClass && (d2 < bestD || (d2 == bestD && t->id < best->id)))) {
      if (!reachable(ctx, d, t)) continue;
      best = t;
      bestClass = cls;
      bestD = d2;
    }
  }
  return best;
}

/**
 * The route point a Drone at (x, y) heads for: the end of the route leg nearest to it, among the leg it is on
 * (the one ending at `from`) and all later ones. Never a point before `from`; of two legs equally near, the
 * earlier.
 */
static double legAhead(base::Array<double> route, double from, double x, double y) {
  const double n = route.length() / 2;
  double best = from;
  double bestD = -1;
  for (double i = base::max(1, from); i < n; i++) {
    const double ax = route[i * 2 - 2];
    const double ay = route[i * 2 - 1];
    const double sx = route[i * 2] - ax;
    const double sy = route[i * 2 + 1] - ay;
    const double len2 = sx * sx + sy * sy;
    double t = len2 > 0 ? ((x - ax) * sx + (y - ay) * sy) / len2 : 0;
    t = base::max(0, base::min(1, t));
    const double px = ax + sx * t - x;
    const double py = ay + sy * t - y;
    const double d2 = px * px + py * py;
    if (bestD < 0 || d2 < bestD - 1e-9) {
      bestD = d2;
      best = i;
    }
  }
  return best;
}

static void followRoute(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> d) {
  const auto route = ctx->routes[d->team][d->lane];
  const double n = route.length() / 2;
  if (d->routeIdx >= n) {
    stopMoving(d);
    return;
  }
  double tx = route[d->routeIdx * 2];
  double ty = route[d->routeIdx * 2 + 1];
  double dx = tx - d->x;
  double dy = ty - d->y;
  if (dx * dx + dy * dy < ARRIVE * ARRIVE) {
    d->routeIdx++;
    if (d->routeIdx >= n) {
      stopMoving(d);
      return;
    }
    tx = route[d->routeIdx * 2];
    ty = route[d->routeIdx * 2 + 1];
  }
  if (isMoving(d) && d->goalX == tx && d->goalY == ty) {
    // On its way to the route point. A planned way round an obstacle is given up as soon as the point can be
    // walked at directly: the plan's own corner points are places several Drones may be sent to at once, and
    // two bodies that want the same spot stand there pushing each other.
    if (d->path.length() == 2 || !lineClear(ctx->grid, ctx->grid->nav, d->x, d->y, tx, ty)) return;
  } else {
    // Coming back from a fight: the march goes on from where the Drone is. The point to head for is the end of
    // the route leg nearest to it, which lies ahead of it along the lane however far the fight took it to the
    // side; the points behind it are never walked back to.
    d->routeIdx = legAhead(route, d->routeIdx, d->x, d->y);
    tx = route[d->routeIdx * 2];
    ty = route[d->routeIdx * 2 + 1];
    dx = tx - d->x;
    dy = ty - d->y;
    if (dx * dx + dy * dy < ARRIVE * ARRIVE && d->routeIdx + 1 < n) {
      d->routeIdx++;
      tx = route[d->routeIdx * 2];
      ty = route[d->routeIdx * 2 + 1];
    }
  }
  if (lineClear(ctx->grid, ctx->grid->nav, d->x, d->y, tx, ty)) {
    steerTo(d, tx, ty);
  } else if (setGoal(ctx, world, d, tx, ty)) {
    // Keep the route point as the goal marker so that the check above recognises it.
    d->goalX = tx;
    d->goalY = ty;
  } else {
    steerTo(d, tx, ty);
  }
}

void updateDrones(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const double leash = ctx->rules->drones->acquisition + LEASH_EXTRA;
  const auto list = world->entities;
  for (double i = 0; i < list.length(); i++) {
    const auto d = list[i];
    if (d->kind != EntityKind::drone || !d->alive || d->isSummon || d->lane < 0) continue;
    if (base::bitAnd(d->cc, CC_FORCED) != 0) {
      const auto fc = forcedControl(base::make<ForcedControlWorld>({.statuses = world->statuses}), d);
      if (fc && fc->kind == ForcedControlResultKind::taunt && base::bitAnd(d->cc, CC_TAUNT) != 0) {
        const auto src = getEntity(world, fc->sourceId);
        d->targetId = src && isAttackable(*src) && src->team != d->team ? src->id : 0;
      } else {
        d->targetId = 0;
      }
      stopMoving(d);
      continue;
    }
    auto t = getEntity(world, d->targetId);
    if (t) {
      const double reach = leash + t->radius;
      if (!isEnemyTarget(d, *t) || distSq(d, *t) > reach * reach || !reachable(ctx, d, *t)) t = base::none;
    }
    // An enemy Operative that attacked an allied one near the Drone comes first while the call lasts.
    const auto called = calledTarget(ctx, world, d, leash);
    if (called) {
      t = called;
    } else if (world->tick >= d->thinkTick) {
      d->thinkTick = world->tick + THINK_INTERVAL;
      const auto best = acquire(ctx, world, d);
      if (best && (!t || targetClass(d, *best) < targetClass(d, *t))) t = best;
    }
    d->targetId = t ? t->id : 0;
    if (!t) {
      followRoute(ctx, world, d);
    } else if (inAttackRange(d, *t)) {
      stopMoving(d);
    } else {
      steerTo(d, t->x, t->y);
    }
  }
}

static base::Ref<Entity> spawnDrone(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, double lane, DroneType type, double slot) {
  const auto route = ctx->routes[team][lane];
  // Formation behind the route start, three abreast, facing down the lane.
  double ux = route[2] - route[0];
  double uy = route[3] - route[1];
  const double len = base::sqrt(ux * ux + uy * uy);
  ux /= len;
  uy /= len;
  const double row = base::floor(slot / 3);
  // Mirrored for team B, so that the Drone with a given slot stands at mirror-image positions for both teams.
  const double col = (base::mod(slot, 3) - 1) * (team == 0 ? 1 : -1);
  const double x = route[0] - ux * row * FORMATION_SPACING - uy * col * FORMATION_SPACING;
  const double y = route[1] - uy * row * FORMATION_SPACING + ux * col * FORMATION_SPACING;
  return createDrone(ctx, world, team, lane, type, x, y);
}

// Creates one Drone of a lane at a position. Its strength follows the match time (optional growth).
base::Ref<Entity> createDrone(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, double lane, DroneType type, double x, double y) {
  const auto rules = ctx->rules->drones;
  const auto d = addEntity(world, EntityKind::drone, base::str(type), team, x, y);
  applyUnitRules(d, rules->types[type]);
  if (rules->growthPerMinute > 0) {
    const double minutes = world->tick / (60 * ctx->rules->tickRate);
    const double factor = 1 + rules->growthPerMinute * minutes;
    d->maxHp *= factor;
    d->hp = d->maxHp;
    d->atkDamage *= factor;
    d->baseAtkDamage = d->atkDamage;
  }
  d->lane = lane;
  d->routeIdx = 1;
  d->prefersStructures = rules->types[type]->prefersStructures;
  d->reward = rules->types[type]->reward;
  d->thinkTick = world->tick + base::mod(d->id, THINK_INTERVAL);
  resolveWalls(ctx->grid, d);
  d->prevX = d->x;
  d->prevY = d->y;
  return d;
}

/** Length of a route (a flat list of x, y pairs). */
static double routeLength(base::Array<double> route) {
  double total = 0;
  for (double i = 2; i < route.length(); i += 2) {
    const double dx = route[i] - route[i - 2];
    const double dy = route[i + 1] - route[i - 1];
    total += base::sqrt(dx * dx + dy * dy);
  }
  return total;
}

/** How far along a route a point is: the arc length of the point of the route nearest to it. */
double routeProgress(base::Array<double> route, double x, double y) {
  double best = 0;
  double bestD = -1;
  double before = 0;
  for (double i = 2; i < route.length(); i += 2) {
    const double ax = route[i - 2];
    const double ay = route[i - 1];
    const double dx = route[i] - ax;
    const double dy = route[i + 1] - ay;
    const double len2 = dx * dx + dy * dy;
    const double len = base::sqrt(len2);
    double t = len2 > 0 ? ((x - ax) * dx + (y - ay) * dy) / len2 : 0;
    t = base::max(0, base::min(1, t));
    const double px = ax + dx * t - x;
    const double py = ay + dy * t - y;
    const double d2 = px * px + py * py;
    if (bestD < 0 || d2 < bestD) {
      bestD = d2;
      best = before + len * t;
    }
    before += len;
  }
  return best;
}

/**
 * Wave rule `reinforceFrontShare`: true if the team's next wave on the lane is reinforced, because an enemy
 * Drone of that lane has come further down the lane than the given share of its length (0.5 is the middle).
 * Read when the wave is created, from positions everybody can see.
 */
bool reinforced(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, double lane) {
  const double share = ctx->rules->waves->reinforceFrontShare;
  if (share <= 0 || ctx->rules->reinforce.length() == 0) return false;
  const auto route = ctx->routes[1 - team][lane];
  const double limit = share * routeLength(route);
  for (const auto& e : world->entities) {
    if (e->kind != EntityKind::drone || !e->alive || e->team == team || e->lane != lane) continue;
    if (routeProgress(route, e->x, e->y) > limit) return true;
  }
  return false;
}

/** Number of siege Drones in a team's wave: one every n-th wave, plus reinforcement while the enemy Gate is down. */
double siegeCount(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, double lane, double waveNumber) {
  const auto rules = ctx->rules;
  double count = rules->drones->siegeEvery > 0 && base::mod(waveNumber, rules->drones->siegeEvery) == 0 ? 1 : 0;
  for (const auto& s : world->structures) {
    if (s->subtype == "gate" && s->team != team && s->lane == lane && !s->alive) count += rules->gate->reinforcementSiege;
  }
  return count;
}

void spawnWaves(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto rules = ctx->rules->drones;
  if (world->tick < rules->firstWave || base::mod(world->tick - rules->firstWave, rules->waveInterval) != 0) return;
  for (double lane = 0; lane < world->lanes.length(); lane++) {
    const double waveNumber = ++world->lanes[lane]->wavesSpawned;
    // The team whose Drones are created first gets the lower ids, and ids break ties (nearest target, same
    // distance). The order therefore alternates by wave and lane, so that neither team keeps that edge.
    const double first = base::mod(waveNumber + lane, 2) == 0 ? 0 : 1;
    // Both answers are read before either wave exists, so that the order of creation does not matter.
    const auto extra = base::Array<bool>{reinforced(ctx, world, 0, lane), reinforced(ctx, world, 1, lane)};
    for (const auto& team : base::Array<double>{first, 1 - first}) {
      double slot = 0;
      for (const auto& part : rules->wave) {
        for (double k = 0; k < part->count; k++) spawnDrone(ctx, world, team, lane, part->type, slot++);
      }
      const double siege = siegeCount(ctx, world, team, lane, waveNumber);
      for (double k = 0; k < siege; k++) spawnDrone(ctx, world, team, lane, DroneType::siege, slot++);
      if (extra[team]) {
        for (const auto& part : ctx->rules->reinforce) {
          for (double k = 0; k < part->count; k++) spawnDrone(ctx, world, team, lane, part->type, slot++);
        }
      }
    }
    world->events.push(base::make<SimEventWave>({.type = SimEventTag::wave, .tick = world->tick, .lane = lane, .wave = waveNumber}));
  }
  emitPublic(world, base::make<ViewEventWave>({.type = ViewEventTag::wave, .tick = world->tick, .wave = world->lanes[0]->wavesSpawned}));
}

}  // namespace cl::sim
