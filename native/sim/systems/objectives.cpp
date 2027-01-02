// Neutral objectives (M5): the buffs of camps, the Relay and the Wrecker. The numbers are in content/balance.json
// under `buffs` and `objectives`; the rule decisions are listed in the README of this package ("M5").
//
// Buffs    A buff is a set of granted Programs with an end tick (programs/runtime.ts, grantPrograms). It is
//          collected from a pickup, ends on its tick, and drops as a pickup again when its holder dies.
// Relay    Held by standing at it. The holder's team sees the trench and earns Credits.
// Wrecker  A neutral machine in its pit. The team of the killing blow gets a mech that joins a lane as a Drone.

#include "sim/systems/objectives.h"
#include "sim/content/data.h"
#include "sim/context.h"
#include "sim/programs/casting.h"
#include "sim/programs/types.h"
#include "sim/systems/economy.h"
#include "sim/systems/events.h"
#include "sim/systems/movement.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"

#include <tuple>

namespace cl::sim {

static base::Opt<base::Ref<HeldBuff>> heldBuff(base::Ref<Player> player, std::string name);
static void removeBuff(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<HeldBuff> b);
static std::tuple<double, double> dropPoint(base::Ref<Grid> g, base::Ref<Entity> e, double x);
static bool inShape(WalkShape s, double x, double y);
static double nearestRoutePoint(base::Array<double> route, double x, double y);

constexpr double PICKUP_RADIUS = 0.6;
/** Metres between the pickups of one Operative that died with several buffs. */
constexpr double DROP_SPACING = 0.9;

// ---- buffs ------------------------------------------------------------------------------------------------------

static base::Opt<base::Ref<HeldBuff>> heldBuff(base::Ref<Player> player, std::string name) {
  for (const auto& b : player->buffs)
    if (b->name == name) return b;
  return base::none;
}

/**
 * Gives a player a buff until `until`. Decision: an Operative holds any number of different buffs; the same
 * buff again does not stack, the later end counts.
 */
void grantBuff(base::Ref<Rt> rt, base::Ref<Player> player, std::string name, double until) {
  const auto have = heldBuff(player, name);
  if (have) {
    if (until > have->until) have->until = until;
    return;
  }
  const auto programs = rt->ctx->buffPrograms.get(name).orElse(base::Array<base::Ref<CompiledProgram>>{});
  player->buffs.push(base::make<HeldBuff>({.name = name, .until = until, .states = grantPrograms(rt, player, programs)}));
}

static void removeBuff(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<HeldBuff> b) {
  revokePrograms(rt, player, b->states);
  const auto i = player->buffs.indexOf(b);
  if (i >= 0) player->buffs.splice(i, 1);
}

/** Buffs end on their tick, wherever their holder is. */
void expireBuffs(base::Ref<Rt> rt) {
  const auto world = rt->world;
  for (const auto& player : world->players) {
    if (player->buffs.length() == 0) continue;
    for (double i = player->buffs.length() - 1; i >= 0; i--) {
      const auto b = player->buffs[i];
      if (world->tick < b->until) continue;
      removeBuff(rt, player, b);
      world->events.push(base::make<SimEventBuff>(
          {.type = SimEventTag::buff, .tick = world->tick, .seat = player->seat, .buff = b->name, .change = SimEventBuffChange::expired}));
    }
  }
}

/** Creates a pickup. `buffUntil` 0: a fresh drop of a camp that grants the full duration when it is collected. */
base::Ref<Entity> dropPickup(base::Ref<MatchContext> ctx, base::Ref<World> world, std::string buff, double x, double y, double buffUntil,
                             double originTeam) {
  const auto p = addEntity(world, EntityKind::pickup, buff, TEAM_NEUTRAL, x, y);
  p->radius = PICKUP_RADIUS;
  p->buffUntil = buffUntil;
  p->originTeam = originTeam;
  const auto lies = world->tick + ctx->rules->camps->pickupTicks;
  // Decision: the clock of a dropped buff keeps running on the ground; the pickup is gone when the buff would be.
  p->expireTick = buffUntil > 0 ? base::min(lies, buffUntil) : lies;
  return p;
}

/**
 * Where a dropped buff lies. Its anchor is where the holder died, or the nearest cell a body of the holder's size
 * can stand on if it died off such ground. The buff lies at `x` on the anchor's row if that point is ground of the
 * anchor's walkable region, else on the anchor itself, so that no drop ends up in or behind a wall.
 */
static std::tuple<double, double> dropPoint(base::Ref<Grid> g, base::Ref<Entity> e, double x) {
  const auto mask = navMaskFor(g, e->radius);
  double ax = e->x;
  double ay = e->y;
  double anchor = cellAt(g, ax, ay);
  if (anchor < 0 || mask->nav[anchor] == 0) {
    // Terrain phasing can take a holder deep into a wall. Let the search reach any cell on the map.
    anchor = nearestNavCell(g, ax, ay, ax, ay, base::max(g->cols, g->rows), mask->nav);
    if (anchor == -1) return {ax, ay};
    const double cx = base::mod(anchor, g->cols);
    ax = (cx + 0.5) * g->cell;
    ay = ((anchor - cx) / g->cols + 0.5) * g->cell;
  }
  const double spot = cellAt(g, x, ay);
  if (spot >= 0 && mask->region[spot] == mask->region[anchor]) return {x, ay};
  return {ax, ay};
}

/**
 * An Operative died: every buff it held falls where it died, as a pickup that carries the buff's end tick.
 * Anybody may collect it: the killer's team steals it, the holder's team saves it. Several buffs are spread along
 * x, but only over ground the Operatives can walk to (dropPoint).
 */
void dropBuffs(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> e) {
  const auto n = player->buffs.length();
  if (n == 0) return;
  const auto world = rt->world;
  const auto held = player->buffs.slice();
  for (double i = 0; i < n; i++) {
    const auto b = held[i];
    removeBuff(rt, player, b);
    world->events.push(base::make<SimEventBuff>(
        {.type = SimEventTag::buff, .tick = world->tick, .seat = player->seat, .buff = b->name, .change = SimEventBuffChange::dropped}));
    if (b->until <= world->tick + 1) continue;
    const auto [x, y] = dropPoint(rt->ctx->grid, e, e->x + (i - (n - 1) / 2) * DROP_SPACING);
    dropPickup(rt->ctx, world, b->name, x, y, b->until, player->team);
  }
}

/**
 * Pickups disappear when their time is up, and are collected by a living Operative that touches them. If several
 * touch one in the same tick the nearest gets it; at the same distance the lower seat on even ticks and the
 * higher seat on odd ticks, so that neither team keeps that edge.
 */
void updatePickups(base::Ref<Rt> rt) {
  const auto ctx = rt->ctx;
  const auto world = rt->world;
  const auto list = world->entities;
  const auto odd = base::mod(world->tick, 2) == 1;
  for (double i = 0; i < list.length(); i++) {
    const auto p = list[i];
    if (p->kind != EntityKind::pickup || p->removed) continue;
    if (world->tick >= p->expireTick) {
      p->removed = true;
      continue;
    }
    base::Opt<base::Ref<Player>> taker;
    base::Opt<base::Ref<Entity>> takerEntity;
    double best = 0;
    for (const auto& player : world->players) {
      const auto o = *getEntity(world, player->entityId);
      if (!o->alive) continue;
      const auto dx = o->x - p->x;
      const auto dy = o->y - p->y;
      const auto reach = o->radius + p->radius;
      const auto d2 = dx * dx + dy * dy;
      if (d2 > reach * reach) continue;
      if (!taker || d2 < best || (d2 == best && odd)) {
        taker = player;
        takerEntity = o;
        best = d2;
      }
    }
    if (!taker || !takerEntity) continue;
    p->removed = true;
    const auto length = ctx->rules->buffTicks.get(p->subtype);
    const auto implemented = length.has();
    const auto until = p->buffUntil > 0 ? p->buffUntil : world->tick + length.orElse(0);
    if (implemented) grantBuff(rt, *taker, p->subtype, until);
    world->events.push(base::make<SimEventPickup>({.type = SimEventTag::pickup,
                                                   .tick = world->tick,
                                                   .seat = taker->seat,
                                                   .buff = p->subtype,
                                                   .originTeam = p->originTeam,
                                                   .fresh = p->buffUntil == 0}));
    for (const auto& team : base::Array<double>{0, 1}) {
      if (base::bitAnd(takerEntity->seenBy, base::shl(1, team)) != 0) {
        world->teamEvents[team].push(base::make<ViewEventPickup>({
            .type = ViewEventTag::pickup,
            .tick = world->tick,
            .entity = displayAlias(*takerEntity, team),
            .buff = p->subtype,
            .implemented = implemented,
            .ticks = implemented ? until - world->tick : 0,
        }));
      }
    }
  }
}

// ---- Relay ------------------------------------------------------------------------------------------------------

static bool inShape(WalkShape s, double x, double y) {
  if (const auto sDisc = s.tryAs<DiscShape>()) {
    const auto dx = x - sDisc->x;
    const auto dy = y - sDisc->y;
    return dx * dx + dy * dy <= sDisc->r * sDisc->r;
  }
  const auto sCapsule = s.as<CapsuleShape>();
  const auto abx = sCapsule->bx - sCapsule->ax;
  const auto aby = sCapsule->by - sCapsule->ay;
  const auto len2 = abx * abx + aby * aby;
  double t = len2 > 0 ? ((x - sCapsule->ax) * abx + (y - sCapsule->ay) * aby) / len2 : 0;
  t = base::max(0, base::min(1, t));
  const auto dx = x - (sCapsule->ax + abx * t);
  const auto dy = y - (sCapsule->ay + aby * t);
  return dx * dx + dy * dy <= sCapsule->r * sCapsule->r;
}

/** True if the point lies in the area the Relay shows to its holder: the map's shapes with the Relay's tags. */
bool inRelaySight(base::Ref<MatchContext> ctx, double x, double y) {
  const auto shapes = ctx->relayArea;
  for (double i = 0; i < shapes.length(); i++)
    if (inShape(shapes[i], x, y)) return true;
  return false;
}

/**
 * The Relay is taken by standing at it. A team makes progress in a tick in which at least one of its living
 * Operatives stands within the capture radius and no enemy Operative does. With both teams there nothing moves;
 * with nobody there (or only the holder) the progress runs back at the same speed. At full progress the team
 * holds the Relay, and for the lock time nobody can make progress. Taking it from the other team is the same
 * capture: there is no neutral step in between.
 */
void updateRelay(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto rules = ctx->rules->relay;
  const auto state = world->relay;
  if (!rules->on || state->entityId == 0 || world->tick < rules->first) return;
  const auto mast = *getEntity(world, state->entityId);
  const auto r2 = rules->captureRadius * rules->captureRadius;
  const base::Array<double> present{0, 0};
  for (const auto& p : world->players) {
    const auto o = *getEntity(world, p->entityId);
    if (!o->alive) continue;
    const auto dx = o->x - mast->x;
    const auto dy = o->y - mast->y;
    if (dx * dx + dy * dy <= r2) present.set(p->team, present[p->team] + 1);
  }
  const auto locked = world->tick < state->lockedUntil;
  double contender = -1;
  if (!locked) {
    if (present[0] > 0 && present[1] == 0)
      contender = 0;
    else if (present[1] > 0 && present[0] == 0)
      contender = 1;
  }
  if (contender == state->owner) contender = -1;
  if (contender >= 0) {
    if (state->capTeam != contender) {
      state->capTeam = contender;
      state->capTicks = 0;
    }
    state->capTicks++;
    if (state->capTicks >= rules->captureTicks) {
      const auto from = state->owner;
      state->owner = contender;
      state->lockedUntil = world->tick + rules->lockTicks;
      state->capTeam = -1;
      state->capTicks = 0;
      mast->team = contender;
      world->events.push(base::make<SimEventObjective>({.type = SimEventTag::objective,
                                                        .tick = world->tick,
                                                        .objective = SimEventObjectiveObjective::relay,
                                                        .change = ObjectiveChange::captured,
                                                        .team = contender,
                                                        .from = from,
                                                        .lane = -1}));
      // Decision: public. The mast shows its holder's colour and both teams' income changes with it.
      emitPublic(world, base::make<ViewEventObjective>({.type = ViewEventTag::objective,
                                                        .tick = world->tick,
                                                        .objective = ViewEventObjectiveObjective::relay,
                                                        .change = ViewEventObjectiveChange::captured,
                                                        .team = teamName(contender),
                                                        .lane = base::none}));
    }
    return;
  }
  const auto contested = present[0] > 0 && present[1] > 0;
  if (state->capTeam >= 0 && !contested) {
    state->capTicks--;
    if (state->capTicks <= 0 || locked) {
      state->capTeam = -1;
      state->capTicks = 0;
    }
  }
}

/** While a team holds the Relay every one of its players earns the Relay's income, alive or dead, like passive income. */
void relayIncome(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto owner = world->relay->owner;
  if (owner < 0) return;
  const auto amount = passiveCreditsAt(world->tick, ctx->rules->relay->incomePerSecond, ctx->rules->tickRate);
  if (amount <= 0) return;
  for (const auto& p : world->players) {
    if (p->team != owner) continue;
    p->credits += amount;
    p->earned += amount;
    p->relayCredits += amount;
  }
}

// ---- Wrecker ----------------------------------------------------------------------------------------------------

/**
 * The lane the mech joins. Decision: the lane on which the taking team is furthest ahead, counted as the enemy
 * structures of the lane that do not stand (destroyed Nodes, Gates that are down); if the lanes are level, the
 * lane whose route passes nearest to the Wrecker's pit; then the first lane of the map. All of it is public.
 */
double wreckerLane(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, double x, double y) {
  double best = 0;
  double bestDown = -1;
  double bestD = 0;
  for (double lane = 0; lane < ctx->laneIds.length(); lane++) {
    double down = 0;
    for (const auto& s : world->structures) {
      if (s->team != team && s->lane == lane && !s->alive) down++;
    }
    const auto route = ctx->routes[team == 0 ? 0 : 1][lane];
    double d = -1;
    for (double i = 0; i < route.length(); i += 2) {
      const auto dx = route[i] - x;
      const auto dy = route[i + 1] - y;
      const auto d2 = dx * dx + dy * dy;
      if (d < 0 || d2 < d) d = d2;
    }
    if (down > bestDown || (down == bestDown && d < bestD)) {
      best = lane;
      bestDown = down;
      bestD = d;
    }
  }
  return best;
}

/** Index of the route point nearest to a position. */
static double nearestRoutePoint(base::Array<double> route, double x, double y) {
  double best = 0;
  double bestD = -1;
  for (double i = 0; i < route.length(); i += 2) {
    const auto dx = route[i] - x;
    const auto dy = route[i + 1] - y;
    const auto d2 = dx * dx + dy * dy;
    if (bestD < 0 || d2 < bestD) {
      bestD = d2;
      best = i / 2;
    }
  }
  return best;
}

/** The mech: a Drone of the taking team that walks from the pit to its lane and then down the lane's route. */
base::Ref<Entity> spawnMech(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, double lane, double x, double y) {
  const auto rules = ctx->rules->wrecker;
  const auto d = addEntity(world, EntityKind::drone, "wrecker", team, x, y);
  applyUnitRules(d, rules->mech);
  d->lane = lane;
  // It joins the route where the route is nearest to the pit and walks on from there.
  d->routeIdx = nearestRoutePoint(ctx->routes[team][lane], x, y);
  d->prefersStructures = true;
  d->reward = rules->mechReward;
  d->thinkTick = world->tick;
  resolveWalls(ctx->grid, d);
  d->prevX = d->x;
  d->prevY = d->y;
  return d;
}

/** Timers of the Wrecker: the neutral machine returns to its pit, and a taken one sets off as a mech. */
void updateWrecker(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto rules = ctx->rules->wrecker;
  const auto state = world->wrecker;
  if (!rules->on || state->entityId == 0) return;
  const auto e = *getEntity(world, state->entityId);
  if (state->joinTick >= 0 && world->tick >= state->joinTick) {
    state->joinTick = -1;
    const auto mech = spawnMech(ctx, world, state->takenBy, state->lane, e->homeX, e->homeY);
    world->events.push(base::make<SimEventObjective>({.type = SimEventTag::objective,
                                                      .tick = world->tick,
                                                      .objective = SimEventObjectiveObjective::wrecker,
                                                      .change = ObjectiveChange::joined,
                                                      .team = state->takenBy,
                                                      .from = -1,
                                                      .lane = state->lane,
                                                      .entityId = mech->id}));
  }
  if (state->respawnTick >= 0 && world->tick >= state->respawnTick) {
    state->respawnTick = -1;
    e->alive = true;
    e->hp = e->maxHp;
    e->x = e->homeX;
    e->y = e->homeY;
    e->prevX = e->x;
    e->prevY = e->y;
    e->targetId = 0;
    e->killer = base::none;
    stopMoving(e);
    for (double s = 0; s < state->hitAt.length(); s++) state->hitAt.set(s, -1);
    world->events.push(base::make<SimEventObjective>({.type = SimEventTag::objective,
                                                      .tick = world->tick,
                                                      .objective = SimEventObjectiveObjective::wrecker,
                                                      .change = ObjectiveChange::spawned,
                                                      .team = -1,
                                                      .from = -1,
                                                      .lane = -1}));
    // Public: the time follows from the published numbers and the last take, which was public too.
    emitPublic(world, base::make<ViewEventObjective>({.type = ViewEventTag::objective,
                                                      .tick = world->tick,
                                                      .objective = ViewEventObjectiveObjective::wrecker,
                                                      .change = ViewEventObjectiveChange::spawned,
                                                      .team = base::none,
                                                      .lane = base::none}));
  }
}

/** Damage to the neutral Wrecker is remembered per seat: it chooses its targets among those who fight it. */
void noteWreckerHit(base::Ref<World> world, base::Ref<Entity> victim, base::Ref<Entity> attacker) {
  if (victim->id != world->wrecker->entityId || attacker->seat < 0) return;
  world->wrecker->hitAt.set(attacker->seat, world->tick);
  if (victim->targetId == 0) victim->targetId = attacker->id;
}

/**
 * Target rule of the neutral Wrecker. Decision: every few seconds, and whenever it has no target, it turns on
 * the attacker with the most Integrity among the Operatives that damaged it within the last two such periods
 * and stand within its leash. A team therefore shares its fire, and one Operative alone takes all of it.
 * Ties: lower seat on even ticks, higher seat on odd ticks. Returns the target or undefined.
 */
base::Opt<base::Ref<Entity>> wreckerTarget(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e,
                                           base::Opt<base::Ref<Entity>> current) {
  const auto rules = ctx->rules->wrecker;
  const auto state = world->wrecker;
  if (current && world->tick < state->retargetTick) return current;
  const auto leash2 = rules->leash * rules->leash;
  const auto odd = base::mod(world->tick, 2) == 1;
  base::Opt<base::Ref<Entity>> best;
  for (const auto& p : world->players) {
    const auto at = state->hitAt[p->seat];
    if (at < 0 || world->tick - at > 2 * rules->retarget) continue;
    const auto o = *getEntity(world, p->entityId);
    if (!o->alive) continue;
    const auto dx = o->x - e->homeX;
    const auto dy = o->y - e->homeY;
    if (dx * dx + dy * dy > leash2) continue;
    if (!best || o->hp > best->hp || (o->hp == best->hp && odd)) best = o;
  }
  if (best)
    state->retargetTick = world->tick + rules->retarget;
  else
    for (double s = 0; s < state->hitAt.length(); s++) state->hitAt.set(s, -1);
  return best;
}

/**
 * The neutral Wrecker was destroyed. The team of the killing blow takes it: every member is paid, the lane is
 * chosen, and after a short delay the mech sets off from the pit. The pit is empty until the respawn time.
 */
void wreckerTaken(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, base::Ref<DamageInstance> killer) {
  const auto rules = ctx->rules->wrecker;
  const auto state = world->wrecker;
  state->respawnTick = world->tick + rules->respawn;
  for (double s = 0; s < state->hitAt.length(); s++) state->hitAt.set(s, -1);
  const auto team = killer->attackerTeam;
  if (team != 0 && team != 1) return;
  state->takenBy = team;
  state->lane = wreckerLane(ctx, world, team, e->homeX, e->homeY);
  state->joinTick = world->tick + rules->joinDelay;
  for (const auto& p : world->players) {
    if (p->team == team) grantCredits(world, p->seat, rules->teamCredits, "wrecker");
  }
  world->events.push(base::make<SimEventObjective>({.type = SimEventTag::objective,
                                                    .tick = world->tick,
                                                    .objective = SimEventObjectiveObjective::wrecker,
                                                    .change = ObjectiveChange::taken,
                                                    .team = team,
                                                    .from = -1,
                                                    .lane = state->lane,
                                                    .seat = killer->attackerSeat}));
  // Decision: public, with the lane. A machine of that size setting off for a lane is not a secret.
  emitPublic(world, base::make<ViewEventObjective>({.type = ViewEventTag::objective,
                                                    .tick = world->tick,
                                                    .objective = ViewEventObjectiveObjective::wrecker,
                                                    .change = ViewEventObjectiveChange::taken,
                                                    .team = teamName(team),
                                                    .lane = ctx->laneIds[state->lane]}));
}

}  // namespace cl::sim
