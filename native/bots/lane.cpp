// Lane play: last hits, denies, fights, sieges, pushing, and holding a position behind the own Drones.
#include "bots/lane.h"

#include "bots/brain.h"
#include "bots/geometry.h"
#include "bots/objectives.h"
#include "sim/content/data.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

namespace {
struct Scene;
struct StandPointT;
struct EngageableT;
}  // namespace

static base::Ref<Scene> readScene(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);
static double tankSeconds(base::Ref<Brain> b, base::Ref<Scene> s, base::Ref<sim::StructureView> t);
static bool dangerous(base::Ref<Brain> b, base::Ref<Scene> s, double x, double y);
static bool inEnemyTowerRange(base::Ref<Scene> s, double x, double y);
static base::Ref<sim::Point> standPoint(base::Ref<Scene> s, base::Ref<StandPointT> t);
static bool engageable(base::Ref<Brain> b, base::Ref<Scene> s, base::Ref<EngageableT> t);
static base::Null<base::Ref<sim::EntityView>> lowest(base::Array<base::Ref<sim::EntityView>> list);
static double countNear(base::Array<base::Ref<sim::EntityView>> list, double x, double y, double range);
static bool favourableFight(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Scene> s, base::Ref<sim::EntityView> enemy, double boost);
static base::Array<sim::Command> fallBack(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double metres);
static base::Null<base::Ref<sim::StructureView>> laneObjective(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);
static void chooseLane(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);
static base::Array<sim::Command> keep(base::Ref<Brain> b, bool wasSieging, base::Array<sim::Command> commands);
static base::Array<sim::Command> leave(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double metres);
static base::Array<sim::Command> holdLane(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Scene> s);
static base::Ref<sim::Point> formationPoint(base::Ref<Brain> b, double at);

namespace {
struct Scene {
  base::Ref<sim::SelfView> me;
  // Enemy Operatives alive according to the kill feed.
  double enemiesAlive;
  base::Array<base::Ref<sim::EntityView>> allyDrones;
  base::Array<base::Ref<sim::EntityView>> enemyDrones;
  base::Array<base::Ref<sim::EntityView>> allyOps;
  base::Array<base::Ref<sim::EntityView>> enemyOps;
  base::Array<base::Ref<sim::StructureView>> enemyTowers;
  base::Array<base::Ref<sim::StructureView>> ownTowers;
};
CL_FIELDS(Scene, me, enemiesAlive, allyDrones, enemyDrones, allyOps, enemyOps, enemyTowers, ownTowers);
}  // namespace

static base::Ref<Scene> readScene(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  const sim::TeamName team = b->init->team;
  const auto s = base::make<Scene>({
      .me = view->self,
      .enemiesAlive = enemiesAlive(b, view),
      .allyDrones = {},
      .enemyDrones = {},
      .allyOps = {},
      .enemyOps = {},
      .enemyTowers = {},
      .ownTowers = {},
  });
  for (const auto& e : view->entities) {
    if (e->kind == sim::EntityViewKind::drone)
      (base::str(e->team) == base::str(team) ? s->allyDrones : s->enemyDrones).push(e);
    else if (e->kind == sim::EntityViewKind::operative && e->id != view->self->id)
      (base::str(e->team) == base::str(team) ? s->allyOps : s->enemyOps).push(e);
  }
  for (const auto& t : view->structures) {
    if (t->status != sim::StructureViewStatus::up) continue;
    (t->team == team ? s->ownTowers : s->enemyTowers).push(t);
  }
  return s;
}

/** Tower fire, in seconds, that a bot must be able to afford before it steps into a tower's range uncovered. */
constexpr double TANK_ENTER = 8;
// With no enemy Operative in sight near the tower, less is enough.
constexpr double TANK_ENTER_UNDEFENDED = 5;
// With every enemy Operative dead, the tower is the only thing shooting.
constexpr double TANK_ENTER_FREE = 2.5;
// Distance within which a bot prefers an attackable objective to pushing Drones.
constexpr double OBJECTIVE_PULL = 18;
// Once a siege is under way the bot stays until this little is left.
constexpr double TANK_STAY = 1.5;

/** Seconds of a tower's fire the bot can take before it would reach its retreat threshold. */
static double tankSeconds(base::Ref<Brain> b, base::Ref<Scene> s, base::Ref<sim::StructureView> t) {
  const auto bal = b->init->balance;
  const auto data = base::field<base::Ref<sim::StructureData>>(bal->structures, t->kind);
  const double base_ = bal->mitigation->base_;
  const double dps = (data->attack->damage * data->attack->attacksPerSecond * base_) / (base_ + s->me->plating);
  return (s->me->integrity - s->me->maxIntegrity * b->persona->retreatAt) / dps;
}

/**
 * A point is dangerous if an enemy tower covers it, unless at least two allied Drones keep the tower busy or the
 * bot is sturdy enough to take its fire for a while.
 */
static bool dangerous(base::Ref<Brain> b, base::Ref<Scene> s, double x, double y) {
  for (const auto& t : s->enemyTowers) {
    if (dist(x, y, t->x, t->y) > t->attackRange + s->me->radius + 1) continue;
    const bool defended = countNear(s->enemyOps, t->x, t->y, t->attackRange + 6) > 0;
    // A group brings the tower down sooner and shares its fire, so each member needs less.
    const double group = 1 + countNear(s->allyOps, s->me->x, s->me->y, 10);
    const double need = s->enemiesAlive == 0 ? TANK_ENTER_FREE : (defended ? TANK_ENTER : TANK_ENTER_UNDEFENDED) / group;
    if (tankSeconds(b, s, t) >= (b->sieging ? TANK_STAY : need)) continue;
    if (t->targetId == s->me->id) return true;
    double cover = 0;
    for (const auto& d : s->allyDrones) {
      if (dist(d->x, d->y, t->x, t->y) <= t->attackRange + d->radius) cover++;
    }
    if (cover < 2) return true;
  }
  return false;
}

static bool inEnemyTowerRange(base::Ref<Scene> s, double x, double y) {
  for (const auto& t : s->enemyTowers) {
    if (dist(x, y, t->x, t->y) <= t->attackRange + s->me->radius + 0.5) return true;
  }
  return false;
}

namespace {
struct StandPointT {
  double x;
  double y;
  double radius;
};
CL_FIELDS(StandPointT, x, y, radius);
}  // namespace

/** Where the bot would stand to attack the target: its own position if in range, else the nearest point in range. */
static base::Ref<sim::Point> standPoint(base::Ref<Scene> s, base::Ref<StandPointT> t) {
  const double reach = s->me->attackRange + t->radius - 0.3;
  const double d = dist(s->me->x, s->me->y, t->x, t->y);
  if (d <= reach) return base::make<sim::Point>({.x = s->me->x, .y = s->me->y});
  return base::make<sim::Point>({.x = t->x + ((s->me->x - t->x) * reach) / d, .y = t->y + ((s->me->y - t->y) * reach) / d});
}

namespace {
struct EngageableT {
  double x;
  double y;
  double radius;
};
CL_FIELDS(EngageableT, x, y, radius);
}  // namespace

static bool engageable(base::Ref<Brain> b, base::Ref<Scene> s, base::Ref<EngageableT> t) {
  const auto p = standPoint(s, base::make<StandPointT>({.x = t->x, .y = t->y, .radius = t->radius}));
  return !dangerous(b, s, p->x, p->y);
}

static base::Null<base::Ref<sim::EntityView>> lowest(base::Array<base::Ref<sim::EntityView>> list) {
  base::Null<base::Ref<sim::EntityView>> best = base::none;
  for (const auto& e : list) {
    if (!best || e->integrity < best->integrity || (e->integrity == best->integrity && e->id < best->id)) best = e;
  }
  return best;
}

static double countNear(base::Array<base::Ref<sim::EntityView>> list, double x, double y, double range) {
  double n = 0;
  for (const auto& e : list)
    if (dist(e->x, e->y, x, y) <= range) n++;
  return n;
}

/** Rough duel estimate from what is public: the enemy's visible Integrity and its purchased Augments. */
static bool favourableFight(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Scene> s, base::Ref<sim::EntityView> enemy, double boost) {
  const auto bal = b->init->balance;
  const auto info = view->players.find([&](base::Ref<sim::PlayerInfo> p) { return p->seat == enemy->seat; });
  const auto lv = [&](std::string id) {
    return info ? info->build->augments.get(id).orElse(0) : 0;
  };
  const auto aug = [&](std::string id) {
    const auto augment = bal->augments.get(id);
    return augment ? augment->perLevel : 0;
  };
  const double theirDamage = bal->operative->attack->damage + lv("weapon") * aug("weapon");
  const double theirRate = bal->operative->attack->attacksPerSecond + lv("fireRate") * aug("fireRate");
  const double theirPlating = bal->operative->plating + lv("plating") * aug("plating");
  const double base_ = bal->mitigation->base_;
  const double myDps = (s->me->attackDamage * b->init->tickRate) / s->me->attackCooldown;
  const double allies = 1 + countNear(s->allyOps, enemy->x, enemy->y, 10);
  const double enemies = countNear(s->enemyOps, s->me->x, s->me->y, 10);
  const double killTime = enemy->integrity / ((myDps * allies * base_) / (base_ + theirPlating));
  const double dieTime = s->me->integrity / ((theirDamage * theirRate * base::max(1, enemies) * base_) / (base_ + s->me->plating));
  return killTime <= dieTime * b->persona->aggression * boost;
}

static base::Array<sim::Command> fallBack(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double metres) {
  const double s = progressOf(b->line, view->self->x, view->self->y);
  const auto p = formationPoint(b, base::max(4, s - metres));
  return moveTo(b, view, p->x, p->y);
}

/**
 * The enemy structure this lane is working on: the one structure of the lane that can be damaged right now, or
 * the Core once the lane's Gate is down.
 */
static base::Null<base::Ref<sim::StructureView>> laneObjective(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  bool gateDown = false;
  base::Null<base::Ref<sim::StructureView>> core = base::none;
  for (const auto& t : view->structures) {
    if (t->team == b->init->team) continue;
    if (t->kind == "core") core = t;
    if (t->lane != b->line->id) continue;
    if (t->status == sim::StructureViewStatus::up && t->vulnerable) return t;
    if (t->kind == "gate" && t->status != sim::StructureViewStatus::up) gateDown = true;
  }
  return gateDown && core && core->status == sim::StructureViewStatus::up && core->vulnerable ? core : base::none;
}

/** Lane play: last hits, denies, fights, structures, pushing, and otherwise a place behind the own Drones. */
base::Array<sim::Command> laneField(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  chooseLane(b, view);
  const auto s = readScene(b, view);
  const auto me = s->me;
  const double reach = me->attackRange;
  const bool wasSieging = b->sieging;
  b->sieging = false;

  // A tower is shooting at me and I cannot afford it: leave its range.
  for (const auto& t : s->enemyTowers) {
    if (t->targetId == me->id && tankSeconds(b, s, t) < (wasSieging ? TANK_STAY : TANK_ENTER)) return fallBack(b, view, 10);
  }
  // From here on the danger test may use the lower threshold if a siege is under way.
  b->sieging = wasSieging;

  // An enemy wave with nothing between it and me: back to the own tower.
  const double alliesClose = countNear(s->allyDrones, me->x, me->y, 10);
  const double threats = countNear(s->enemyDrones, me->x, me->y, 8);
  bool ownTowerClose = false;
  for (const auto& t : s->ownTowers)
    if (dist(t->x, t->y, me->x, me->y) <= 8) ownTowerClose = true;
  const bool sturdy = me->integrity > threats * 60 + me->maxIntegrity * b->persona->retreatAt;
  if (threats >= 3 && alliesClose == 0 && !ownTowerClose && !sturdy) return leave(b, view, 8);

  const auto inReach = [&](base::Ref<sim::EntityView> e, double extra) {
    return dist(e->x, e->y, me->x, me->y) <= reach + e->radius + extra;
  };

  const auto lastHit = lowest(s->enemyDrones.filter([&](base::Ref<sim::EntityView> e) {
    return e->integrity <= me->attackDamage && inReach(e, 4) &&
           engageable(b, s, base::make<EngageableT>({.x = e->x, .y = e->y, .radius = e->radius}));
  }));
  if (lastHit) return keep(b, wasSieging, attack(b, view, *lastHit));

  if (b->persona->deny) {
    const auto deny = lowest(s->allyDrones.filter(
        [&](base::Ref<sim::EntityView> e) { return e->integrity <= me->attackDamage && e->integrity < e->maxIntegrity * 0.5 && inReach(e, 2); }));
    if (deny) return keep(b, wasSieging, attack(b, view, *deny, true));
  }

  // The objective comes before fights and before the wave when it is close or when nobody is alive to defend it:
  // damage to a structure is permanent, and a defender standing in its base heals faster than it can be hurt.
  const auto objective = laneObjective(b, view);
  if (objective && engageable(b, s, base::make<EngageableT>({.x = objective->x, .y = objective->y, .radius = objective->radius}))) {
    const double d = dist(objective->x, objective->y, me->x, me->y);
    if (s->enemiesAlive == 0 || d <= reach + objective->radius + OBJECTIVE_PULL) {
      b->sieging = true;
      if (objective->visible) return attack(b, view, *objective);
      const auto p = standPoint(s, base::make<StandPointT>({.x = objective->x, .y = objective->y, .radius = objective->radius}));
      return moveTo(b, view, p->x, p->y);
    }
  }

  const double enemiesNear = countNear(s->enemyOps, me->x, me->y, 10);
  const double alliesNear = 1 + countNear(s->allyOps, me->x, me->y, 10);
  const bool provoked = view->tick - b->attackedTick <= 2 * b->init->tickRate;
  auto foe = lowest(s->enemyOps.filter([&](base::Ref<sim::EntityView> e) { return inReach(e, 4); }));
  if (provoked) {
    const auto attacker = s->enemyOps.find([&](base::Ref<sim::EntityView> e) { return e->id == b->attackerId && inReach(e, 4); });
    if (attacker) foe = *attacker;
  }
  if (foe) {
    const auto p = standPoint(s, base::make<StandPointT>({.x = foe->x, .y = foe->y, .radius = foe->radius}));
    const bool towerOk = !inEnemyTowerRange(s, p->x, p->y) || !dangerous(b, s, p->x, p->y);
    // Someone who is being shot at fights back unless the duel is clearly lost.
    const bool odds = favourableFight(b, view, s, *foe, provoked ? 1.3 : 1);
    if (towerOk && enemiesNear <= alliesNear && odds) return keep(b, wasSieging, attack(b, view, *foe));
    if (provoked && !odds) return leave(b, view, 8);
  }
  if (enemiesNear > alliesNear) return leave(b, view, 8);

  base::Null<base::Ref<sim::StructureView>> structure = base::none;
  double structureD = base::Infinity;
  for (const auto& t : s->enemyTowers) {
    if (!t->visible || !t->vulnerable) continue;
    const double d = dist(t->x, t->y, me->x, me->y);
    if (d <= reach + t->radius + 8 && d < structureD && engageable(b, s, base::make<EngageableT>({.x = t->x, .y = t->y, .radius = t->radius}))) {
      structure = t;
      structureD = d;
    }
  }
  if (structure) {
    b->sieging = true;
    return attack(b, view, *structure);
  }

  const auto push = lowest(s->enemyDrones.filter([&](base::Ref<sim::EntityView> e) {
    return inReach(e, 5) && engageable(b, s, base::make<EngageableT>({.x = e->x, .y = e->y, .radius = e->radius}));
  }));
  if (push) return keep(b, wasSieging, attack(b, view, *push));

  if (me->inBase && b->init->map->lanes.length() > 1) {
    // Take the lane exit before setting a long route. Bots crossing behind the Core can push each other against
    // its collision footprint, where the move order stays active even though they cannot advance.
    const auto base_ = b->init->map->bases.find([&](base::Ref<sim::MapBase> p) { return p->team == b->init->team; });
    const auto exit = base_ ? b->line->pts.find([&](base::Ref<sim::Point> p) { return dist(base_->x, base_->y, p->x, p->y) > base_->r + 1; })
                            : base::Opt<base::Ref<sim::Point>>{};
    if (exit) {
      const auto p = formationPoint(b, progressOf(b->line, exit->x, exit->y));
      return moveTo(b, view, p->x, p->y);
    }
  }
  // Nothing to shoot at: walk to the lane's objective if it can be attacked, with Drone cover or by taking its fire.
  if (objective && engageable(b, s, base::make<EngageableT>({.x = objective->x, .y = objective->y, .radius = objective->radius}))) {
    b->sieging = true;
    if (objective->visible) return attack(b, view, *objective);
    const auto p = standPoint(s, base::make<StandPointT>({.x = objective->x, .y = objective->y, .radius = objective->radius}));
    return moveTo(b, view, p->x, p->y);
  }
  b->sieging = false;
  return holdLane(b, view, s);
}

// The whole team converges on a lane whose enemy Gate is down: that is the way to the Core while it is open.
// Structure states are public, so every bot of a team reaches the same decision without talking.
static void chooseLane(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  base::Null<std::string> focus = base::none;
  for (const auto& t : view->structures) {
    if (t->team == b->init->team || t->kind != "gate" || t->status == sim::StructureViewStatus::up || t->lane == base::none) continue;
    if (t->lane == b->homeLane) {
      focus = t->lane;
      break;
    }
    if (focus == base::none) focus = t->lane;
  }
  // The jungler joins the lane of a Wrecker's mech for a while (objectives.ts), unless a Gate is down.
  b->line = b->lines.get(focus.has() ? *focus : mechLane(b, view).orElse(b->homeLane)).orElse(b->line);
}

/** Keeps the siege flag while the bot shoots at something else for a moment. */
static base::Array<sim::Command> keep(base::Ref<Brain> b, bool wasSieging, base::Array<sim::Command> commands) {
  b->sieging = wasSieging;
  return commands;
}

static base::Array<sim::Command> leave(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double metres) {
  b->sieging = false;
  return fallBack(b, view, metres);
}

/** Stand a little behind the frontmost allied Drone of the lane; without Drones, at the own foremost tower. */
static base::Array<sim::Command> holdLane(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Scene> s) {
  double front = -1;
  for (const auto& d : s->allyDrones) {
    if (d->lane != b->line->id) continue;
    const double p = progressOf(b->line, d->x, d->y);
    if (p > front) front = p;
  }
  double anchor = 8;
  for (const auto& t : s->ownTowers) {
    if (t->lane != b->line->id) continue;
    const double p = progressOf(b->line, t->x, t->y);
    if (p > anchor) anchor = p;
  }
  // Never walk back just because the own Drones ahead have died: hold the ground reached, short of enemy towers.
  const double here = progressOf(b->line, s->me->x, s->me->y);
  double want = front < 0 ? base::max(anchor - 2, here) : base::max(front - b->persona->standoff, here, 6);
  auto p = pointAt(b->line, want);
  for (double i = 0; i < 10 && dangerous(b, s, p->x, p->y); i++) {
    want -= 3;
    p = pointAt(b->line, want);
  }
  p = formationPoint(b, want);
  return moveTo(b, view, p->x, p->y);
}

static base::Ref<sim::Point> formationPoint(base::Ref<Brain> b, double at) {
  const auto p = pointAt(b->line, at);
  const auto ahead = pointAt(b->line, at + 1);
  const double dx = ahead->x - p->x;
  const double dy = ahead->y - p->y;
  const auto len = base::sqrt(dx * dx + dy * dy);
  return len > 0.01 ? base::make<sim::Point>({.x = p->x - (dy / len) * b->lateral, .y = p->y + (dx / len) * b->lateral}) : p;
}

}  // namespace cl::bots
