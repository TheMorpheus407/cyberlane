// Neutral objectives for the default bots: buff pickups, the Relay, the Wrecker and its mech (M5). The same
// rules as the script packages use (content/scripts/common/objectives.lua).
//
// A team of bots does not talk, but every member reads the same team view. Each question is answered from what
// the whole team sees (positions and Integrity of allies, the public state of the objectives, the kill feed),
// so every member reaches the same answer about who goes:
//
//   pickups  the ally nearest to a pickup takes it, if it is close enough for its role and the place is safe;
//   Relay    the nearest fit ally captures it when it is free or the enemy's and not locked; while the team
//            holds it and the mast shows an enemy capture, as many allies as there are enemies go to defend;
//   Wrecker  up to three fit allies near enough go when the team outnumbers the enemy by two (after a won
//            fight) and can afford its fire, or when the enemy has it low; they gather outside its leash,
//            start together, and leave when they are outnumbered at the pit or too hurt;
//   mech     when a Wrecker is taken (the lane is announced) the jungler plays that lane for a while.
#include "bots/objectives.h"

#include "bots/brain.h"
#include "bots/geometry.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

namespace {
struct Scene;
struct CountNearList;
struct SidePointO;
struct SidePointResult;
}  // namespace

static base::Record<double, Role> PICKUP_REACH();
static base::Record<double, Role> RELAY_REACH();
static base::Ref<Scene> read(base::Ref<sim::PlayerView> view);
static double countNear(base::Array<base::Ref<CountNearList>> list, double x, double y, double range);
static double rank(base::Ref<Scene> s, double x, double y, double fit = 0);
static bool hasCharges(base::Ref<sim::PlayerView> view, double seat);
static bool wanted(base::Ref<sim::PlayerView> view, base::Ref<Scene> s, base::Ref<sim::EntityView> p);
static base::Null<base::Array<sim::Command>> grab(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Scene> s, Role role);
static bool underEnemyTower(base::Ref<sim::PlayerView> view, double x, double y);
static base::Ref<SidePointResult> sidePoint(base::Ref<Brain> b, base::Ref<SidePointO> o, double metres);
static base::Null<base::Ref<sim::EntityView>> nearestInReach(base::Ref<sim::PlayerView> view, base::Array<base::Ref<sim::EntityView>> list,
                                                             double extra);
static base::Null<base::Array<sim::Command>> relay(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Scene> s, Role role,
                                                   base::Ref<sim::ObjectiveView> r);
static double attackRate(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double seat);
static base::Null<base::Array<sim::Command>> wrecker(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Scene> s,
                                                     base::Ref<sim::ObjectiveView> w);

static base::Record<double, Role> PICKUP_REACH() {
  static thread_local const base::Record<double, Role> value = {{Role::lane, 14}, {Role::jungle, 34}};
  return value;
}

static base::Record<double, Role> RELAY_REACH() {
  static thread_local const base::Record<double, Role> value = {{Role::lane, 40}, {Role::jungle, 90}};
  return value;
}

constexpr double RETRY_SECONDS = 20;
constexpr double WRECKER_PARTY = 3;
constexpr double WRECKER_REACH = 75;
constexpr double FIT_SHARE = 0.6;
constexpr double COMMIT_SECONDS = 40;
constexpr double GATHER_SECONDS = 14;
constexpr double MECH_SECONDS = 70;

namespace {
struct Mate {
  double x;
  double y;
  double integrity;
  double maxIntegrity;
  double seat;
};
CL_FIELDS(Mate, x, y, integrity, maxIntegrity, seat);

struct Scene {
  base::Array<base::Ref<Mate>> team;
  base::Array<base::Ref<sim::EntityView>> allyOps;
  base::Array<base::Ref<sim::EntityView>> enemyOps;
  base::Array<base::Ref<sim::EntityView>> enemyDrones;
  base::Array<base::Ref<sim::EntityView>> pickups;
  base::Array<base::Ref<sim::EntityView>> sensors;
  base::Null<base::Ref<sim::EntityView>> wrecker;
};
CL_FIELDS(Scene, team, allyOps, enemyOps, enemyDrones, pickups, sensors, wrecker);
}  // namespace

static base::Ref<Scene> read(base::Ref<sim::PlayerView> view) {
  const auto me = view->self;
  const auto s = base::make<Scene>(
      {.team = {base::make<Mate>({.x = me->x, .y = me->y, .integrity = me->integrity, .maxIntegrity = me->maxIntegrity, .seat = me->seat})},
       .allyOps = {},
       .enemyOps = {},
       .enemyDrones = {},
       .pickups = {},
       .sensors = {},
       .wrecker = base::none});
  for (const auto& e : view->entities) {
    if (e->kind == sim::EntityViewKind::operative && e->id != me->id) {
      if (e->team == base::enumFrom<sim::ViewTeam>(base::str(view->team))) {
        s->allyOps.push(e);
        s->team.push(base::make<Mate>({.x = e->x, .y = e->y, .integrity = e->integrity, .maxIntegrity = e->maxIntegrity, .seat = e->seat}));
      } else {
        s->enemyOps.push(e);
      }
    } else if (e->kind == sim::EntityViewKind::drone && e->team != base::enumFrom<sim::ViewTeam>(base::str(view->team)))
      s->enemyDrones.push(e);
    else if (e->kind == sim::EntityViewKind::pickup)
      s->pickups.push(e);
    else if (e->kind == sim::EntityViewKind::sensor && e->team != base::enumFrom<sim::ViewTeam>(base::str(view->team)))
      s->sensors.push(e);
    else if (e->kind == sim::EntityViewKind::neutral && e->subtype == "wrecker")
      s->wrecker = e;
  }
  return s;
}

namespace {
struct CountNearList {
  double x;
  double y;
};
CL_FIELDS(CountNearList, x, y);
}  // namespace

static double countNear(base::Array<base::Ref<CountNearList>> list, double x, double y, double range) {
  double n = 0;
  for (const auto& e : list)
    if (dist(e->x, e->y, x, y) <= range) n++;
  return n;
}

/** My place among the living allies by distance to a point (1 = nearest); `fit` leaves out allies below that share. */
static double rank(base::Ref<Scene> s, double x, double y, double fit) {
  const auto me = s->team[0];
  const auto mine = dist(me->x, me->y, x, y);
  double place = 1;
  for (double i = 1; i < s->team.length(); i++) {
    const auto a = s->team[i];
    if (a->integrity < a->maxIntegrity * fit) continue;
    const auto d = dist(a->x, a->y, x, y);
    if (d < mine || (d == mine && a->seat < me->seat)) place++;
  }
  return place;
}

static bool hasCharges(base::Ref<sim::PlayerView> view, double seat) {
  const auto info = view->players.get(seat);
  return info != base::none && info->programs != base::none &&
         info->programs->some([&](base::Ref<sim::ProgramStateView> p) { return p->maxCharges > 0; });
}

static bool wanted(base::Ref<sim::PlayerView> view, base::Ref<Scene> s, base::Ref<sim::EntityView> p) {
  const auto buff = p->buffs.get(0);
  if (!buff) return false;
  const auto enemyNear =
      countNear(s->enemyOps.map([&](base::Ref<sim::EntityView> e) { return base::make<CountNearList>({.x = e->x, .y = e->y}); }), p->x, p->y, 15) > 0;
  const auto held = view->self->buffs.find([&](base::Ref<sim::BuffView> b) { return b->name == buff->name; });
  if (held && held->ticksLeft >= buff->ticksLeft && !enemyNear) return false;
  if (buff->name == "OVERCLOCK" && !hasCharges(view, view->self->seat) && !enemyNear) {
    for (const auto& a : s->allyOps)
      if (hasCharges(view, a->seat) && dist(a->x, a->y, p->x, p->y) <= 20) return false;
  }
  return true;
}

static base::Null<base::Array<sim::Command>> grab(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Scene> s, Role role) {
  const auto me = view->self;
  const auto mem = b->objectives;
  // A pickup can lie nearer a wall than a body may walk (a buff drops where its holder died). A route then ends on
  // the walkable cell nearest the bot, out of touch, and walking there again would stand still for good: when the
  // last move went to a pickup, is long done and the bot is still out of reach, the bot leaves that pickup.
  mem->unreached = mem->unreached.filter([&](double id) { return s->pickups.some([&](base::Ref<sim::EntityView> p) { return p->id == id; }); });
  if (me->order == sim::SelfViewOrder::none && view->window - b->lastWindow > 2) {
    for (const auto& p : s->pickups) {
      if (b->lastKey == moveKey(p->x, p->y) && dist(me->x, me->y, p->x, p->y) >= 0.7) mem->unreached.push(p->id);
    }
  }
  base::Null<base::Ref<sim::EntityView>> best = base::none;
  double bestD = base::Infinity;
  for (const auto& p : s->pickups) {
    if (mem->unreached.includes(p->id)) continue;
    const auto d = dist(me->x, me->y, p->x, p->y);
    const auto inTime = (d / base::max(1, me->moveSpeed)) * b->init->tickRate + 15 < p->expiresIn;
    if (d > PICKUP_REACH()[role] || !inTime || d >= bestD || rank(s, p->x, p->y) != 1 || !wanted(view, s, p)) continue;
    if (countNear(s->enemyOps.map([&](base::Ref<sim::EntityView> e) { return base::make<CountNearList>({.x = e->x, .y = e->y}); }), p->x, p->y, 9) >
        1 + countNear(s->allyOps.map([&](base::Ref<sim::EntityView> e) { return base::make<CountNearList>({.x = e->x, .y = e->y}); }), p->x, p->y, 9))
      continue;
    if (underEnemyTower(view, p->x, p->y)) continue;
    best = p;
    bestD = d;
  }
  return best ? base::Null<base::Array<sim::Command>>(moveTo(b, view, best->x, best->y)) : base::none;
}

static bool underEnemyTower(base::Ref<sim::PlayerView> view, double x, double y) {
  for (const auto& t : view->structures) {
    if (t->team != view->team && t->status == sim::StructureViewStatus::up && dist(t->x, t->y, x, y) <= t->attackRange + 1.5) return true;
  }
  return false;
}

namespace {
struct SidePointO {
  double x;
  double y;
};
CL_FIELDS(SidePointO, x, y);

struct SidePointResult {
  double x;
  double y;
};
CL_FIELDS(SidePointResult, x, y);
}  // namespace

/** A point at an objective on the side of the own base. */
static base::Ref<SidePointResult> sidePoint(base::Ref<Brain> b, base::Ref<SidePointO> o, double metres) {
  return base::make<SidePointResult>({.x = o->x + (b->init->team == sim::TeamName::A ? -metres : metres), .y = o->y});
}

static base::Null<base::Ref<sim::EntityView>> nearestInReach(base::Ref<sim::PlayerView> view, base::Array<base::Ref<sim::EntityView>> list,
                                                             double extra) {
  const auto me = view->self;
  base::Null<base::Ref<sim::EntityView>> best = base::none;
  for (const auto& e : list) {
    if (dist(e->x, e->y, me->x, me->y) > me->attackRange + e->radius + extra) continue;
    if (!best || e->integrity < best->integrity || (e->integrity == best->integrity && e->id < best->id)) best = e;
  }
  return best;
}

static base::Null<base::Array<sim::Command>> relay(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Scene> s, Role role,
                                                   base::Ref<sim::ObjectiveView> r) {
  const auto me = view->self;
  const auto mem = b->objectives;
  const auto hz = b->init->tickRate;
  if (!r->up) return base::none;
  const auto d = dist(me->x, me->y, r->x, r->y);
  if (d > RELAY_REACH()[role] || me->integrity < me->maxIntegrity * (b->persona->retreatAt + 0.15)) return base::none;
  const auto enemies = countNear(s->enemyOps.map([&](base::Ref<sim::EntityView> e) { return base::make<CountNearList>({.x = e->x, .y = e->y}); }),
                                 r->x, r->y, r->captureRadius + 6);
  if (r->owner == view->team) {
    if (r->capturingTeam == base::none || r->capturingTeam == view->team) return base::none;
    if (rank(s, r->x, r->y, 0.4) > base::min(3, base::max(1, enemies))) return base::none;
  } else {
    const auto walkTicks = (d / base::max(1, me->moveSpeed)) * hz;
    if (r->lockedUntilTick != base::none && *r->lockedUntilTick - view->tick > walkTicks) return base::none;
    if (view->tick < mem->retry || rank(s, r->x, r->y, 0.5) > 1) return base::none;
  }
  if (enemies > 1 + countNear(s->allyOps.map([&](base::Ref<sim::EntityView> e) { return base::make<CountNearList>({.x = e->x, .y = e->y}); }), r->x,
                              r->y, 12)) {
    mem->retry = view->tick + RETRY_SECONDS * hz;
    return base::none;
  }
  const auto foe = enemies > 0 ? nearestInReach(view, s->enemyOps, 3) : base::none;
  if (foe) return attack(b, view, *foe);
  const auto p = sidePoint(b, base::make<SidePointO>({.x = r->x, .y = r->y}), 3);
  return moveTo(b, view, p->x, p->y);
}

/** Damage per second of a player's basic attacks, from its public build. */
static double attackRate(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double seat) {
  const auto bal = b->init->balance;
  const auto info = view->players.get(seat);
  const auto lv = [&](std::string id) {
    return info ? info->build->augments.get(id).orElse(0) : 0;
  };
  const auto per = [&](std::string id) {
    const auto augment = bal->augments.get(id);
    return augment ? augment->perLevel : 0;
  };
  return (bal->operative->attack->damage + lv("weapon") * per("weapon")) *
         (bal->operative->attack->attacksPerSecond + lv("fireRate") * per("fireRate"));
}

namespace {
struct GroupEntry {
  base::Ref<Mate> a;
  double d;
};
CL_FIELDS(GroupEntry, a, d);
}  // namespace

static base::Null<base::Array<sim::Command>> wrecker(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Scene> s,
                                                     base::Ref<sim::ObjectiveView> w) {
  const auto me = view->self;
  const auto mem = b->objectives;
  const auto hz = b->init->tickRate;
  if (!w->up) {
    mem->commit = 0;
    return base::none;
  }
  if (view->tick < mem->block) return base::none;
  const auto data = b->init->balance->objectives->wrecker;
  const auto group = s->team.map([&](base::Ref<Mate> a) { return base::make<GroupEntry>({.a = a, .d = dist(a->x, a->y, w->x, w->y)}); })
                         .filter([&](base::Ref<GroupEntry> g) { return g->a->integrity >= g->a->maxIntegrity * FIT_SHARE && g->d <= WRECKER_REACH; })
                         .sort([&](base::Ref<GroupEntry> p, base::Ref<GroupEntry> q) { return p->d != q->d ? p->d - q->d : p->a->seat - q->a->seat; })
                         .slice(0, WRECKER_PARTY);
  const auto size = group.length();
  const auto member = group.some([&](base::Ref<GroupEntry> g) { return g->a->seat == me->seat; });
  double rate = 0;
  double weakest = base::Infinity;
  for (const auto& g : group) {
    rate += attackRate(b, view, g->a->seat);
    weakest = base::min(weakest, g->a->integrity);
  }
  const auto atPit = countNear(s->team.map([&](base::Ref<Mate> e) { return base::make<CountNearList>({.x = e->x, .y = e->y}); }), w->x, w->y, 16);
  const auto enemiesAtPit =
      countNear(s->enemyOps.map([&](base::Ref<sim::EntityView> e) { return base::make<CountNearList>({.x = e->x, .y = e->y}); }), w->x, w->y, 16);
  const auto unit = s->wrecker;
  const auto left = unit ? unit->integrity : data->neutral->integrity;
  const auto low = unit != base::none && unit->integrity < unit->maxIntegrity * 0.3;
  if (mem->commit > view->tick) {
    if ((enemiesAtPit > atPit && !low) || me->integrity < me->maxIntegrity * (b->persona->retreatAt + 0.1)) {
      mem->commit = 0;
      mem->block = view->tick + RETRY_SECONDS * hz;
      return base::none;
    }
  } else {
    mem->commit = 0;
    if (!member || size < 2 || rate <= 0) return base::none;
    const auto base_ = b->init->balance->mitigation->base_;
    const auto seconds = left / rate;
    const auto fire = (data->neutral->attack->damage * data->neutral->attack->attacksPerSecond * base_) / (base_ + me->plating);
    const auto affordable = (seconds * fire) / size <= weakest * 0.5;
    double alliesAlive = 0;
    for (const auto& p : view->players)
      if (p->team == view->team && p->alive == true) alliesAlive++;
    const auto outnumber = enemiesAlive(b, view) <= alliesAlive - 2;
    const auto contested = unit != base::none && unit->integrity < unit->maxIntegrity * 0.45 && enemiesAtPit <= size;
    // Measured: going for it at even numbers, just because the group is quick
    // enough, cost a team more farm than the mech returned. So: after a won fight, or to take it from the enemy.
    if (!(affordable && seconds <= 40 && outnumber) && !contested) return base::none;
    mem->commit = view->tick + COMMIT_SECONDS * hz;
    mem->gather = view->tick + GATHER_SECONDS * hz;
  }
  const auto started = unit != base::none && unit->integrity < unit->maxIntegrity;
  if (!started && atPit < size && view->tick < mem->gather) {
    const auto p = sidePoint(b, base::make<SidePointO>({.x = w->x, .y = w->y}), data->leashRange + 2.5);
    return moveTo(b, view, p->x, p->y);
  }
  if (unit) return attack(b, view, *unit);
  const auto p = sidePoint(b, base::make<SidePointO>({.x = w->x, .y = w->y}), me->attackRange);
  return moveTo(b, view, p->x, p->y);
}

/**
 * One window of objective play, or null if the window belongs to the role. Called after the walk home was
 * decided and before the lane or the jungle.
 */
base::Null<base::Array<sim::Command>> objectiveField(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, Role role) {
  const auto mem = b->objectives;
  for (const auto& ev : view->events) {
    if (const auto evObjective = ev.tryAs<sim::ViewEventObjective>();
        evObjective && evObjective->objective == sim::ViewEventObjectiveObjective::wrecker &&
        evObjective->change == sim::ViewEventObjectiveChange::taken && evObjective->lane != base::none) {
      mem->mech = base::make<ObjectiveMemoryMech>({.lane = *evObjective->lane, .until = view->tick + MECH_SECONDS * b->init->tickRate});
      mem->commit = 0;
    }
  }
  if (!view->self->alive) return base::none;
  const auto s = read(view);
  if (view->objectives.length() == 0 && s->pickups.length() == 0 && s->sensors.length() == 0) return base::none;
  const auto picked = grab(b, view, s, role);
  if (picked) return picked;
  for (const auto& o : view->objectives) {
    if (o->type != sim::ObjectiveViewType::wrecker) continue;
    const auto cmd = wrecker(b, view, s, o);
    if (cmd) return cmd;
  }
  for (const auto& o : view->objectives) {
    if (o->type != sim::ObjectiveViewType::relay) continue;
    const auto cmd = relay(b, view, s, role, o);
    if (cmd) return cmd;
  }
  // An enemy Sensor whose holder is out of sight keeps watching: shoot it down when nothing else is going on.
  if (s->enemyOps.length() == 0 && (role == Role::jungle || s->enemyDrones.length() == 0)) {
    for (const auto& e : s->sensors) {
      if (e->sourceId == base::none && dist(e->x, e->y, view->self->x, view->self->y) <= view->self->attackRange + e->radius)
        return attack(b, view, e);
    }
  }
  return base::none;
}

/** The lane the jungler should play right now because a Wrecker's mech walks it, or null. */
base::Null<std::string> mechLane(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  const auto m = b->objectives->mech;
  return b->jungle && m != base::none && view->tick < m->until && b->lines.has(m->lane) ? base::Null<std::string>(m->lane) : base::none;
}

}  // namespace cl::bots
