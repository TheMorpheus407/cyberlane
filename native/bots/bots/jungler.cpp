// Jungler: clears camps by what they are worth for the time they take, and plays its lane while none is up.
// It learns the state of a camp only by looking: a camp it finds empty is assumed to return one respawn later.
//
// Worth (M5): the Credits of the camp plus, for a buff camp, a guess of what the buff is worth (the pickup falls
// at the camp's post and is collected by objectives.ts). Buff camps of the enemy half are on the list once the
// match is a few minutes old, while the bot is healthy and no enemy is near.
#include "bots/bots/jungler.h"

#include "bots/api.h"
#include "bots/brain.h"
#include "bots/geometry.h"
#include "bots/home.h"
#include "bots/lane.h"
#include "bots/objectives.h"
#include "sim/content/data.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

namespace {
struct CampMemory;
struct Duty;
}  // namespace

static base::Record<double> BUFF_WORTH();
static base::Array<base::Ref<sim::EntityView>> members(base::Ref<sim::PlayerView> view, base::Ref<CampMemory> camp);
static double myRate(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);
static double integrityNeeded(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<CampMemory> camp);
static double score(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<CampMemory> camp);
static bool mayInvade(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<CampMemory> camp);
static base::Array<sim::Command> jungleField(base::Ref<Brain> b, base::Array<base::Ref<CampMemory>> camps, base::Ref<Duty> duty,
                                             base::Ref<sim::PlayerView> view);

namespace {
struct CampMemory {
  std::string type;
  double x;
  double y;
  base::Null<std::string> buff;
  /** On the bot's own half of the map. */
  bool own;
  /** Ticks until the camp returns after it was cleared. */
  double respawn;
  /** Tick from which the bot expects the camp to be up. */
  double nextUp;
};
CL_FIELDS(CampMemory, type, x, y, buff, own, respawn, nextUp);
}  // namespace

/** Radius around a camp centre within which neutrals count as its members. */
constexpr double CAMP_RADIUS = 6;
constexpr double CAMPS_PER_LANE_VISIT = 3;
constexpr double LANE_VISIT_SECONDS = 45;
/** What a buff is counted as, in Credits, when a camp is chosen. First guesses. */
static base::Record<double> BUFF_WORTH() {
  static thread_local const base::Record<double> value = {{"BITE", 70}, {"ESCORT", 40}, {"OVERCLOCK", 70}};
  return value;
}
/** OVERCLOCK on a build without charges only keeps it from the enemy. */
constexpr double BUFF_WORTH_UNUSED = 15;
constexpr double INVADE_AFTER_SECONDS = 240;
constexpr double INVADE_SHARE = 0.7;
constexpr double INVADE_CLEAR = 18;
constexpr double INVADE_RETRY_SECONDS = 30;
/** A walk through the alleys is longer than the straight line. */
constexpr double DETOUR = 1.3;

namespace {
struct Duty {
  double cleared;
  double laneUntil;
};
CL_FIELDS(Duty, cleared, laneUntil);
}  // namespace

static base::Array<base::Ref<sim::EntityView>> members(base::Ref<sim::PlayerView> view, base::Ref<CampMemory> camp) {
  return view->entities.filter([&](base::Ref<sim::EntityView> e) {
    return e->kind == sim::EntityViewKind::neutral && !e->inert && e->subtype == camp->type && dist(e->x, e->y, camp->x, camp->y) <= CAMP_RADIUS;
  });
}

static double myRate(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  return (view->self->attackDamage * b->init->tickRate) / view->self->attackCooldown;
}

/** Integrity the bot wants before it starts a camp, from the published camp numbers. */
static double integrityNeeded(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<CampMemory> camp) {
  const auto bal = b->init->balance;
  const auto type = bal->camps->types.get(camp->type);
  if (!type) return 0;
  const auto me = view->self;
  const auto clearTime = (type->count * type->integrity) / myRate(b, view);
  const auto incoming =
      (type->count * type->attack->damage * type->attack->attacksPerSecond * bal->mitigation->base_) / (bal->mitigation->base_ + me->plating);
  // Members die one after another, so on average a bit more than half of them are hitting.
  return incoming * clearTime * 0.6 + me->maxIntegrity * b->persona->retreatAt;
}

/** Worth per second of walking to a camp and clearing it. */
static double score(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<CampMemory> camp) {
  const auto bal = b->init->balance;
  const auto type = bal->camps->types[camp->type];
  const auto me = view->self;
  double worth = type->count * type->credits;
  const auto data = camp->buff != base::none ? bal->buffs.get(*camp->buff) : base::none;
  if (camp->buff != base::none && data && data->implemented) {
    double buff = BUFF_WORTH().get(*camp->buff).orElse(40);
    if (camp->buff == "OVERCLOCK" && !me->programs.some([&](base::Ref<sim::ProgramStateView> p) { return p->maxCharges > 0; }))
      buff = BUFF_WORTH_UNUSED;
    // A buff the bot holds for most of its length already adds little.
    for (const auto& held : me->buffs) {
      if (held->name == camp->buff && held->ticksLeft > 0.5 * data->durationSeconds * b->init->tickRate) buff *= 0.25;
    }
    worth += buff;
  }
  const auto walk = (dist(me->x, me->y, camp->x, camp->y) * DETOUR) / base::max(1, me->moveSpeed);
  const auto clear = (type->count * type->integrity) / myRate(b, view);
  return worth / (walk + clear + 3);
}

/** Only buff camps of the enemy half, only healthy, only with no enemy near. */
static bool mayInvade(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<CampMemory> camp) {
  const auto data = camp->buff != base::none ? b->init->balance->buffs.get(*camp->buff) : base::none;
  if (!data || !data->implemented) return false;
  const auto me = view->self;
  if (view->timeSeconds < INVADE_AFTER_SECONDS || me->integrity < me->maxIntegrity * INVADE_SHARE) return false;
  return !view->entities.some([&](base::Ref<sim::EntityView> e) {
    return e->kind == sim::EntityViewKind::operative && base::str(e->team) != base::str(view->team) && dist(e->x, e->y, me->x, me->y) <= INVADE_CLEAR;
  });
}

static base::Array<sim::Command> jungleField(base::Ref<Brain> b, base::Array<base::Ref<CampMemory>> camps, base::Ref<Duty> duty,
                                             base::Ref<sim::PlayerView> view) {
  const auto me = view->self;
  for (const auto& camp : camps) {
    const auto seen = members(view, camp);
    if (seen.length() > 0) {
      camp->nextUp = base::min(camp->nextUp, view->tick);
    } else if (dist(me->x, me->y, camp->x, camp->y) < 4 && view->tick >= camp->nextUp) {
      camp->nextUp = view->tick + camp->respawn;
      // After every few camps the Jungler spends a while on its lane.
      duty->cleared++;
      if (base::mod(duty->cleared, CAMPS_PER_LANE_VISIT) == 0) duty->laneUntil = view->tick + LANE_VISIT_SECONDS * b->init->tickRate;
    }
  }
  if (mechLane(b, view) != base::none || view->tick < duty->laneUntil) return laneField(b, view);
  base::Null<base::Ref<CampMemory>> pick = base::none;
  double pickScore = 0;
  for (const auto& camp : camps) {
    if (view->tick < camp->nextUp || !(camp->own || mayInvade(b, view, camp))) continue;
    const auto s = score(b, view, camp);
    if (!pick || s > pickScore) {
      pick = camp;
      pickScore = s;
    }
  }
  if (!pick) return laneField(b, view);
  if (!pick->own) {
    // Driven off a camp of the enemy half: leave it alone for a while.
    double enemies = 0;
    double allies = 1;
    for (const auto& e : view->entities) {
      if (e->kind != sim::EntityViewKind::operative || e->id == me->id || dist(e->x, e->y, me->x, me->y) > 12) continue;
      if (base::str(e->team) == base::str(view->team))
        allies++;
      else
        enemies++;
    }
    if (enemies > allies) {
      pick->nextUp = view->tick + INVADE_RETRY_SECONDS * b->init->tickRate;
      return laneField(b, view);
    }
  }
  const auto seen = members(view, *pick);
  if (seen.length() == 0) return moveTo(b, view, pick->x, pick->y);
  auto target = seen[0];
  bool untouched = true;
  for (const auto& e : seen) {
    if (e->integrity < e->maxIntegrity) untouched = false;
    if (e->integrity < target->integrity || (e->integrity == target->integrity && e->id < target->id)) target = e;
  }
  // Do not start a camp that would have to be abandoned half way: heal first.
  if (untouched && me->integrity < integrityNeeded(b, view, *pick) && me->integrity < me->maxIntegrity * 0.95) {
    b->mode = BrainMode::home;
    return moveTo(b, view, b->spawn->x, b->spawn->y);
  }
  return attack(b, view, target);
}

namespace {
class CreateJunglerObject : public Bot {
 public:
  explicit CreateJunglerObject(base::Ref<BotInit> init) : brain(createBrain(init, false)) {
    brain->jungle = true;
    const auto ticks = [&](double seconds) {
      return base::round(seconds * init->tickRate);
    };
    const auto firstSpawn = ticks(init->balance->camps->firstSpawnSeconds);
    camps = init->map->camps.filter([&](base::Ref<sim::MapCamp> c) { return init->balance->camps->types.has(c->type); })
                .map([&](base::Ref<sim::MapCamp> c) {
                  return base::make<CampMemory>(
                      {.type = c->type,
                       .x = c->x,
                       .y = c->y,
                       .buff = c->buff,
                       .own = c->side == init->team,
                       .respawn = ticks(init->balance->camps->types[c->type]->respawnSeconds.orElse(init->balance->camps->respawnSeconds)),
                       .nextUp = firstSpawn});
                });
    duty = base::make<Duty>({.cleared = 0, .laneUntil = 0});
  }

  base::Array<sim::Command> onWindow(base::Ref<sim::PlayerView> view) override {
    if (view->winner != base::none) return {};
    // Without camps on the map (Backstreet) the Jungler is a Laner.
    if (const auto home = homeLogic(brain, view)) return *home;
    if (const auto objective = objectiveField(brain, view, Role::jungle)) return *objective;
    return camps.length() > 0 ? jungleField(brain, camps, duty, view) : laneField(brain, view);
  }

 private:
  base::Ref<Brain> brain;
  base::Array<base::Ref<CampMemory>> camps;
  base::Ref<Duty> duty;
};
}  // namespace

base::Ref<Bot> createJungler(base::Ref<BotInit> init) {
  return base::create<CreateJunglerObject>(init);
}

}  // namespace cl::bots
