// The objectives as the client reads them (src/game/objectives.ts): pickups, buffs on Operatives, Sensors, the
// Relay, the Wrecker and its mech, camps, the announcements and the minimap's marks, from views of the real core.
// The information tests compare two worlds that differ only in what team A cannot see: what the client would draw,
// announce or put on the minimap for team A must not differ.
#include "client/game/objectives.h"
#include "base/base.h"
#include "base/inexact.h"
#include "base/test.h"
#include "league/content.h"
#include "sim/content/data.h"
#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/systems/damage.h"
#include "sim/systems/objectives.h"
#include "sim/systems/step.h"
#include "sim/types.h"
#include "sim/view/types.h"
#include "sim/view/view.h"
#include "sim/world/entity.h"
#include "sim/world/world.h"

namespace cl::client {

static base::Ref<league::MatchContent> content() {
  static thread_local const auto value = league::loadContent("district", "4v4");
  return value;
}
static base::Json district() {
  static thread_local const auto value = base::readJsonFile(base::contentPath("maps/district.json"));
  return value;
}
static base::Ref<sim::MapData> map() {
  static thread_local const auto value = base::fromJson<base::Ref<sim::MapData>>(district());
  return value;
}
constexpr double A = 0;
constexpr double A2 = 1;
constexpr double B = 4;
constexpr double B2 = 5;
static base::Ref<sim::Point> RELAY() {
  static thread_local const auto value = base::make<sim::Point>({.x = 120, .y = 47});
  return value;
}
static base::Ref<sim::Point> PIT() {
  static thread_local const auto value = base::make<sim::Point>({.x = 120, .y = 103});
  return value;
}

namespace {
struct Scene {
  base::Ref<sim::MatchContext> ctx;
  base::Ref<sim::World> world;
  base::Ref<ObjectiveRules> rules;
  base::Array<base::Ref<CampMemory>> memory;
};
CL_FIELDS(Scene, ctx, world, rules, memory);
}  // namespace

/** District with both objectives in play from the first second and the waves held back. */
static base::Ref<Scene> scene(base::JsonObject extra = {}) {
  const auto patch =
      base::JsonObject{{"objectives", base::JsonObject{{"relay", base::JsonObject{{"firstSeconds", 1}}},
                                                       {"wrecker", base::JsonObject{{"firstSpawnSeconds", 1}, {"respawnSeconds", 100}}}}},
                       {"drones", base::JsonObject{{"firstWaveSeconds", 100000}}}};
  patch.assign(extra);
  const auto balance = sim::mergeBalance(content()->balance, patch);
  const auto ctx = sim::createContext(content()->map, balance, content()->mode, content()->pricing);
  const auto world = sim::createWorld(ctx, 7);
  for (const auto& s : world->structures) s->atkDamage = 0;
  return base::make<Scene>({.ctx = ctx,
                            .world = world,
                            .rules = objectiveRules(base::castJson<base::Ref<ObjectiveRulesBalance>>(base::toJson(balance))),
                            .memory = {base::create<CampMemory>(), base::create<CampMemory>()}});
}

static base::Ref<sim::Entity> op(base::Ref<Scene> s, double seat) {
  return *sim::getEntity(s->world, s->world->players[seat]->entityId);
}
static void place(base::Ref<Scene> s, base::Ref<sim::Entity> e, double x, double y) {
  e->x = x;
  e->y = y;
  e->prevX = x;
  e->prevY = y;
  e->path = {};
  e->pathIdx = 0;
  sim::refreshDerived(s->ctx, s->world);
}
static void run(base::Ref<Scene> s, double ticks) {
  for (double i = 0; i < ticks; i++) sim::step(s->ctx, s->world);
}
static void hit(base::Ref<Scene> s, base::Ref<sim::Entity> target, double amount, base::Ref<sim::Entity> attacker) {
  sim::applyDamage(s->ctx, s->world, target,
                   base::make<sim::DamageInstance>(
                       {.targetId = target->id,
                        .amount = amount,
                        .type = sim::DamageType::override_,
                        .sourceKind = attacker->kind == sim::EntityKind::operative ? sim::SourceKind::basicAttack : sim::SourceKind::drone,
                        .attackerId = attacker->id,
                        .attackerTeam = attacker->team,
                        .attackerSeat = attacker->seat,
                        .programId = base::none,
                        .tick = s->world->tick}));
}
static void give(base::Ref<Scene> s, double seat, std::string name, double seconds = 120) {
  sim::grantBuff(base::make<sim::Rt>({.ctx = s->ctx, .world = s->world}), s->world->players[seat], name, s->world->tick + seconds * 30);
  run(s, 2);
}
static base::Ref<sim::PlayerView> view(base::Ref<Scene> s, double seat) {
  return sim::buildPlayerView(s->ctx, s->world, seat);
}

/** Steps one tick at a time until the view of seat A meets `pred` (events last one window); the views of A and B. */
static base::Record<base::Ref<sim::PlayerView>, double> until(base::Ref<Scene> s, base::Fn<bool(base::Ref<sim::PlayerView>)> pred, double max) {
  for (double i = 0; i < max; i++) {
    run(s, 1);
    const auto a = view(s, A);
    if (pred(a)) return {{A, a}, {B, view(s, B)}};
  }
  throw base::Error(base::cat("condition not met within ", max, " ticks"));
}

/** What the client derives for a seat: the world state (the fog is not needed: camps fall back to memory). */
static base::Ref<WorldState> state(base::Ref<Scene> s, double seat, base::Opt<base::Ref<sim::PlayerView>> vArg = base::none) {
  const auto v = vArg ? *vArg : view(s, seat);
  return worldStateFromView(v, map(), s->memory[seat < 4 ? 0 : 1], s->rules, [](double, double) { return false; });
}

/** Everything the client would draw, announce or mark from one view, as one string. */
static std::string derived(base::Ref<Scene> s, double seat) {
  const auto v = view(s, seat);
  const auto st = state(s, seat, v);
  return base::stringify(base::JsonObject{
      {"st", base::toJson(st)}, {"marks", base::toJson(minimapMarks(st, 30))}, {"said", base::toJson(announcementsOf(v->events, v->team, map()))}});
}

CL_TEST("the published numbers: buff lengths, the camps' return per type, OVERCLOCK's boosts read from its definition") {
  const auto r = objectiveRules(base::castJson<base::Ref<ObjectiveRulesBalance>>(base::toJson(content()->balance)));
  test::deepEqual(r->buffTicks, base::Record<double>{{"ESCORT", 3600}, {"BITE", 3600}, {"OVERCLOCK", 3600}});
  test::deepEqual(base::Array<double>{r->respawnTicks, (*r->respawnByType)["discs"], *r->pickupTicks}, base::Array<double>{2700, 4500, 900});
  test::deepEqual(r->overclock, base::JsonObject{{"regen", 1}, {"recharge", 0.3}}, "the bar's tag says what the definition does");
  test::deepEqual(base::Array<double>{*r->relayFirstTick, *r->relayLockTicks, *r->relayIncomePerSecond, *r->wreckerLeash, *r->wreckerRespawnTicks},
                  base::Array<double>{3600, 2700, 0.5, 10.5, 9000});
}

CL_TEST("pickups: a camp's fresh drop with the time it lies and the time it gives; a holder's dropped buff runs on") {
  const auto s = scene();
  run(s, 30 * 30 + 1);
  const auto a = op(s, A);
  const auto index = s->ctx->map->camps.findIndex([](base::Ref<sim::MapCamp> c) { return c->buff == "BITE" && c->side == sim::TeamName::A; });
  const auto camp = s->ctx->map->camps[index];
  place(s, a, camp->x + 4, camp->y);
  for (const auto& id : s->world->camps[index]->members) hit(s, *sim::getEntity(s->world, id), 9999, a);
  run(s, 1);
  auto st = state(s, A);
  test::equal(st->pickups.length(), 1);
  const auto p = st->pickups[0];
  test::deepEqual(base::JsonArray{p->buff, p->x, p->y, p->dropped, p->gives}, base::JsonArray{"BITE", camp->x, camp->y, false, 120 * 30});
  test::equal(p->expiresIn, 30 * 30 - 1, "it lies 30 s");
  test::ok(p->left > 0.99 && p->left <= 1);
  // The camp is known as cleared, back when its respawn time after the drop has passed (buff camps: 150 s).
  const auto c = st->camps.find([&](base::Ref<CampState> x) { return x->id == camp->id; });
  test::equal(c->phase, CampPhase::cleared);
  test::equal(c->respawnTick, s->world->tick - 1 + 150 * 30);
  // The holder of BITE dies far from the camp: its buff falls with what was left, and the clock runs on.
  const auto b = op(s, B);
  place(s, a, 120, 62);
  place(s, b, 124, 62);
  give(s, A, "BITE", 40);
  hit(s, a, 99999, b);
  run(s, 1);
  // Team A's holder is offline and nobody of team A sees the place: team B, standing there, sees the drop.
  test::equal(state(s, A)->pickups.some([](base::Ref<PickupState> x) { return x->dropped; }), false, "team A does not see where its holder fell");
  st = state(s, B);
  const auto dropped = st->pickups.find([](base::Ref<PickupState> x) { return x->dropped; });
  test::ok(dropped, "the dropped buff lies where its holder died");
  test::equal(dropped->buff, "BITE");
  test::ok(dropped->gives < 40 * 30 && dropped->gives > 38 * 30, base::cat("it gives what was left (", dropped->gives, ")"));
  test::ok(dropped->expiresIn <= 30 * 30 && dropped->expiresIn >= 30 * 30 - 3,
           base::cat("it lies no longer than a camp's pickup (", dropped->expiresIn, ")"));
  run(s, 60);
  const auto later = state(s, B)->pickups.find([](base::Ref<PickupState> x) { return x->dropped; });
  test::equal(later->gives, dropped->gives - 60, "its time runs on the ground");
  const auto marks = minimapMarks(state(s, B), 30).filter([](MinimapMark m) { return m.is<MinimapMarkPickup>(); });
  test::ok(marks.some([](MinimapMark m) { return m.is<MinimapMarkPickup>() && m.as<MinimapMarkPickup>()->dropped; }),
           "the minimap marks it as dropped");
}

CL_TEST("buffs on Operatives: own and allied always, enemies only while seen, with their time left") {
  const auto s = scene();
  run(s, 31);
  place(s, op(s, A), 60, 75);
  place(s, op(s, A2), 64, 75);
  place(s, op(s, B), 180, 75);
  give(s, A, "BITE");
  give(s, A2, "OVERCLOCK", 60);
  give(s, B, "ESCORT");
  auto st = state(s, A);
  test::deepEqual(st->ownBuffs.map([](base::Ref<CarrierState> b) { return b->buff; }), base::Array<std::string>{"BITE"});
  test::deepEqual(
      st->carriers
          .map([&](base::Ref<CarrierState> c) { return base::Array<std::string>{c->unitId == view(s, A)->self->id ? "self" : "ally", c->buff}; })
          .sort([](base::Array<std::string> a, base::Array<std::string> b) { return base::compare(a.join(","), b.join(",")); }),
      base::Array<base::Array<std::string>>{{"ally", "OVERCLOCK"}, {"self", "BITE"}});
  const auto oc = st->carriers.find([](base::Ref<CarrierState> c) { return c->buff == "OVERCLOCK"; });
  test::ok(oc && oc->left > 0.49 && oc->left <= 0.5, "60 s of 120 s left");
  test::ok(!st->carriers.some([](base::Ref<CarrierState> c) { return c->team == sim::TeamName::B; }),
           "the enemy's ESCORT is unknown while it is not seen");
  test::ok(!st->sensors.some([](base::Ref<SensorState> x) { return x->team == sim::TeamName::B; }), "and so are its Sensors");
  // The enemy comes into sight.
  place(s, op(s, B), 70, 75);
  run(s, 2);
  st = state(s, A);
  const auto enemy = st->carriers.find([](base::Ref<CarrierState> c) { return c->team == sim::TeamName::B; });
  test::equal(enemy->buff, "ESCORT");
  const auto sensors = st->sensors.filter([](base::Ref<SensorState> x) { return x->team == sim::TeamName::B; });
  test::equal(sensors.length(), 2, "its Sensors are seen with it");
  test::ok(sensors.every([&](base::Ref<SensorState> x) { return x->holderId == enemy->unitId && !x->detects && x->maxIntegrity == 150; }),
           "they name their seen holder; that they detect is told to their own team only");
  const auto own = state(s, B)->sensors.filter([](base::Ref<SensorState> x) { return x->team == sim::TeamName::B; });
  test::ok(own.every([](base::Ref<SensorState> x) { return x->detects; }), "team B knows its Sensors detect");
}

CL_TEST("the Relay: closed until its start, a capture seen at the mast, the holder and its lock public, announced to both") {
  const auto s = scene(base::JsonObject{
      {"objectives", base::JsonObject{{"relay", base::JsonObject{{"firstSeconds", 10}}}, {"wrecker", base::JsonObject{{"firstSpawnSeconds", 1}}}}}});
  run(s, 30);
  auto r = state(s, A)->relay;
  test::ok(r);
  test::deepEqual(base::JsonArray{r->up, base::toJson(r->opensAt), base::toJson(r->owner), base::toJson(r->capturing)},
                  base::JsonArray{false, 300, nullptr, nullptr});
  const auto closed = minimapMarks(state(s, A), 30).find([](MinimapMark m) { return m.is<MinimapMarkRelay>(); });
  test::equal(closed && (*closed).is<MinimapMarkRelay>() ? (*closed).as<MinimapMarkRelay>()->opensIn : base::Null<double>(-1), 9,
              "the minimap counts down to its opening");
  run(s, 300 - s->world->tick);
  place(s, op(s, A), RELAY()->x - 2, RELAY()->y);
  run(s, 4 * 30);
  r = state(s, A)->relay;
  test::ok(r && r->up && r->capturing == sim::TeamName::A && r->progress.has() && *r->progress > 0.45 && *r->progress < 0.55,
           base::cat("capturing, half way (", r ? base::toJson(r->progress).stringify() : "undefined", ")"));
  const auto enemy = state(s, B)->relay;
  test::deepEqual(base::JsonArray{enemy->visible, base::toJson(enemy->capturing), base::toJson(enemy->progress)},
                  base::JsonArray{false, nullptr, nullptr}, "team B does not see the mast: it knows nothing of the capture");
  const auto views =
      until(s, [](base::Ref<sim::PlayerView> v) { return v->events.some([](sim::ViewEvent e) { return e.is<sim::ViewEventObjective>(); }); }, 200);
  for (const auto& seat : base::Array<double>{A, B}) {
    const auto v = views[seat];
    const auto st = state(s, seat, v);
    test::equal(st->relay->owner, sim::TeamName::A, "the holder is public");
    test::ok(st->relay->lockedUntil.has() && st->relay->lockedUntil.orElse(0) > s->world->tick, "and its lock");
    const auto said = announcementsOf(v->events, v->team, map());
    test::equal(said.length(), 1);
    test::equal(said[0]->text, seat == A ? "Your team holds the Relay" : "The enemy took the Relay");
    test::deepEqual(base::JsonArray{base::toJson(said[0]->team), base::toJson(said[0]->at)}, base::JsonArray{"A", base::toJson(RELAY())});
  }
  const auto mark = minimapMarks(state(s, B), 30).find([](MinimapMark m) { return m.is<MinimapMarkRelay>(); });
  test::deepEqual(mark, base::JsonObject{{"kind", "relay"},
                                         {"x", RELAY()->x},
                                         {"y", RELAY()->y},
                                         {"owner", "A"},
                                         {"locked", true},
                                         {"capturing", nullptr},
                                         {"progress", nullptr},
                                         {"opensIn", nullptr}});
}

CL_TEST("the Wrecker: its return public, its fight seen only at the pit, the take announced with its lane, the mech a Drone of its team") {
  const auto s =
      scene(base::JsonObject{{"objectives", base::JsonObject{{"relay", base::JsonObject{{"firstSeconds", 1}}},
                                                             {"wrecker", base::JsonObject{{"firstSpawnSeconds", 5}, {"respawnSeconds", 100}}}}}});
  run(s, 30);
  auto w = state(s, A)->wrecker;
  test::deepEqual(base::JsonArray{w->up, base::toJson(w->respawnTick), base::toJson(w->seen)}, base::JsonArray{false, 150, nullptr},
                  "before its first spawn: when it stands is public");
  test::equal(clockOf(w->respawnTick.orElse(0) - s->world->tick, 30), "0:04");
  const auto up =
      until(s, [](base::Ref<sim::PlayerView> v) { return v->events.some([](sim::ViewEvent e) { return e.is<sim::ViewEventObjective>(); }); }, 200);
  for (const auto& seat : base::Array<double>{A, B})
    test::equal(announcementsOf(up[seat]->events, up[seat]->team, map())[0]->text, "The Wrecker stands in its pit", "both teams hear it stands");
  const auto a = op(s, A);
  place(s, a, PIT()->x - 4, PIT()->y);
  run(s, 2);
  hit(s, *sim::getEntity(s->world, s->world->wrecker->entityId), 100, a);
  run(s, 30);
  w = state(s, A)->wrecker;
  test::ok(w && w->up && w->seen && w->seen->integrity < w->seen->maxIntegrity, "team A sees it, hurt");
  test::equal(w->seen->targetId, view(s, A)->self->id, "and that it turned on the attacker");
  test::deepEqual(base::JsonArray{base::toJson(state(s, B)->wrecker->seen), state(s, B)->wrecker->up}, base::JsonArray{nullptr, true},
                  "team B knows only that it stands");
  const auto markA = minimapMarks(state(s, A), 30).find([](MinimapMark m) { return m.is<MinimapMarkWrecker>(); });
  test::equal(markA && (*markA).is<MinimapMarkWrecker>() &&
                  (*minimapMarks(state(s, A), 30).find([](MinimapMark m) { return m.is<MinimapMarkWrecker>(); })).as<MinimapMarkWrecker>()->fighting,
              true);
  test::equal((*minimapMarks(state(s, B), 30).find([](MinimapMark m) { return m.is<MinimapMarkWrecker>(); })).as<MinimapMarkWrecker>()->fighting,
              false, "team B's minimap does not show the fight");
  hit(s, *sim::getEntity(s->world, s->world->wrecker->entityId), 99999, a);
  const auto taken =
      until(s, [](base::Ref<sim::PlayerView> vv) { return vv->events.some([](sim::ViewEvent e) { return e.is<sim::ViewEventObjective>(); }); }, 10);
  for (const auto& seat : base::Array<double>{A, B}) {
    const auto vv = taken[seat];
    const auto said = announcementsOf(vv->events, vv->team, map());
    test::equal(said.length(), 1);
    test::equal(said[0]->text, seat == A ? "Your team took the Wrecker: its mech joins the bottom lane"
                                         : "The enemy took the Wrecker: its mech comes down the bottom lane");
    test::deepEqual(base::JsonArray{base::toJson(said[0]->lane), base::toJson(said[0]->at)},
                    base::JsonArray{"bottom", base::JsonObject{{"x", 120}, {"y", 125}}});
    const auto st = state(s, seat, vv);
    test::deepEqual(base::JsonArray{st->wrecker->up, base::toJson(st->wrecker->lastTakenBy), base::toJson(st->wrecker->lane)},
                    base::JsonArray{false, "A", "bottom"});
    test::equal((*minimapMarks(st, 30).find([](MinimapMark m) { return m.is<MinimapMarkWrecker>(); })).as<MinimapMarkWrecker>()->returnsIn, 100);
  }
  run(s, 5 * 30 + 1);
  const auto mechs = state(s, A)->mechs;
  test::equal(mechs.length(), 1, "the mech sets off, seen by its team");
  test::deepEqual(base::JsonArray{base::toJson(mechs[0]->team), base::toJson(mechs[0]->lane), mechs[0]->maxIntegrity},
                  base::JsonArray{"A", "bottom", 3000});
  test::ok(
      minimapMarks(state(s, A), 30).some([](MinimapMark m) { return m.is<MinimapMarkMech>() && m.as<MinimapMarkMech>()->team == sim::TeamName::A; }));
}

namespace {
struct ViewWithCamps : sim::PlayerView {
  base::Json camps;
};
CL_FIELDS_EXTENDS(ViewWithCamps, sim::PlayerView, camps);
}  // namespace

CL_TEST("camps: waiting before the first spawn, cleared while watched with its return tick, remembered out of sight") {
  const auto discs = *map()->camps.find([](base::Ref<sim::MapCamp> c) { return c->type == "discs"; });
  const auto rules = base::make<CampRulesLegacy>({.firstSpawnTicks = 900, .respawnTicks = 2700});
  const auto ent = [](double id, double x, double y) {
    return base::make<sim::EntityView>({.id = id,
                                        .kind = sim::EntityViewKind::neutral,
                                        .subtype = "discs",
                                        .team = sim::ViewTeam::N,
                                        .x = x,
                                        .y = y,
                                        .radius = 0.4,
                                        .integrity = 100,
                                        .maxIntegrity = 100,
                                        .seat = -1,
                                        .lane = base::none,
                                        .targetId = base::none,
                                        .sourceId = base::none,
                                        .inert = false,
                                        .shield = 0,
                                        .moveSpeed = 0,
                                        .effects = {},
                                        .disabled = false,
                                        .rooted = false,
                                        .casting = base::none,
                                        .vx = 0,
                                        .vy = 0,
                                        .rangeLeft = 0,
                                        .program = base::none,
                                        .vision = 0,
                                        .hidden = false,
                                        .buffs = {},
                                        .expiresIn = 0,
                                        .detects = false,
                                        .attackCharge = 0});
  };
  const auto v = [](double tick, base::Array<base::Ref<sim::EntityView>> entities, base::JsonObject extra = {}) {
    const auto result = base::create<ViewWithCamps>();
    result->tick = tick;
    result->entities = entities;
    result->structures = {};
    result->players = {};
    result->events = {};
    result->zones = {};
    result->objectives = {};
    result->camps = extra.get("camps").orElse(base::Json{});
    return result;
  };
  const auto mem = base::create<CampMemory>();
  const auto sees = [&](double x, double y) {
    return base::inexact::hypot(x - discs->x, y - discs->y) < 3;
  };
  auto st = worldStateFromView(v(300, {}), map(), mem, rules, sees);
  test::equal(st->camps.find([&](base::Ref<CampState> c) { return c->id == discs->id; })->phase, CampPhase::waiting);
  test::equal(st->camps.find([&](base::Ref<CampState> c) { return c->id == discs->id; })->respawnTick, 900);
  st = worldStateFromView(v(1500, {ent(4, discs->x, discs->y)}), map(), mem, rules, sees);
  test::equal(st->camps.find([&](base::Ref<CampState> c) { return c->id == discs->id; })->phase, CampPhase::up);
  st = worldStateFromView(v(1530, {}), map(), mem, rules, sees);
  const auto c = st->camps.find([&](base::Ref<CampState> x) { return x->id == discs->id; });
  test::deepEqual(base::JsonArray{base::toJson(c->phase), base::toJson(c->respawnTick)}, base::JsonArray{"cleared", 1500 + 2700});
  st = worldStateFromView(v(2000, {}), map(), mem, rules, [](double, double) { return false; });
  test::equal(st->camps.find([&](base::Ref<CampState> x) { return x->id == discs->id; })->phase, CampPhase::cleared,
              "out of sight the team remembers");
  const auto far = *map()->camps.find([&](base::Ref<sim::MapCamp> x) { return x->id != discs->id; });
  test::equal(st->camps.find([&](base::Ref<CampState> x) { return x->id == far->id; })->phase, CampPhase::unknown);
  // A camps list in the view (a later core) wins over the inference.
  // The source hands the list in as a key of the view; here it is worldStateFromView's own argument (objectives.h, ListedCamp).
  st = worldStateFromView(
      v(2100, {}), map(), base::create<CampMemory>(), rules, [](double, double) { return true; },
      base::Array<base::Ref<ListedCamp>>{base::make<ListedCamp>({.id = discs->id, .alive = false, .respawnTick = 6000})});
  test::deepEqual(base::JsonArray{base::toJson(st->camps.find([&](base::Ref<CampState> x) { return x->id == discs->id; })->phase),
                                  base::toJson(st->camps.find([&](base::Ref<CampState> x) { return x->id == discs->id; })->respawnTick)},
                  base::JsonArray{"cleared", 6000});
}

// ---- information ------------------------------------------------------------------------------------------------

CL_TEST("information: enemy buffs, Sensors and a pickup in the fog change nothing the client draws, announces or marks") {
  const auto x = scene();
  const auto y = scene();
  for (const auto& s : base::Array<base::Ref<Scene>>{x, y}) {
    run(s, 31);
    place(s, op(s, B), 166, 60);
    place(s, op(s, B2), 170, 62);
    run(s, 2);
  }
  // Only in x: team B holds two buffs (ESCORT with its Sensors), and a pickup lies at its camp.
  give(x, B, "ESCORT");
  give(x, B2, "BITE");
  sim::dropPickup(x->ctx, x->world, "OVERCLOCK", 148.5, 61, 0, 1);
  run(y, 4);
  for (double w = 0; w < 20; w++) {
    run(x, 3);
    run(y, 3);
    test::equal(derived(x, A), derived(y, A), base::cat("window ", w));
  }
  test::notEqual(derived(x, B), derived(y, B), "team B does know its own buffs");
  // The holder of BITE dies out of team A's sight: the drop is neither drawn nor announced for team A.
  for (const auto& s : base::Array<base::Ref<Scene>>{x, y}) hit(s, op(s, B2), 99999, op(s, A));
  run(x, 1);
  run(y, 1);
  for (double w = 0; w < 5; w++) {
    run(x, 3);
    run(y, 3);
    test::equal(derived(x, A), derived(y, A), base::cat("after the death, window ", w));
  }
}

CL_TEST("information: a capture of the Relay and a fight at the Wrecker out of sight are neither drawn nor announced") {
  const auto x = scene();
  const auto y = scene();
  for (const auto& s : base::Array<base::Ref<Scene>>{x, y}) run(s, 31);
  // In x team B captures the Relay and fights the Wrecker; in y the same Operatives stand just outside.
  place(x, op(x, B), RELAY()->x + 3, RELAY()->y);
  place(y, op(y, B), RELAY()->x + 8, RELAY()->y);
  for (const auto& s : base::Array<base::Ref<Scene>>{x, y}) place(s, op(s, B2), PIT()->x + 5, PIT()->y);
  hit(x, *sim::getEntity(x->world, x->world->wrecker->entityId), 300, op(x, B2));
  for (double t = 0; t < 8 * 30 - 9; t += 3) {
    run(x, 3);
    run(y, 3);
    test::equal(derived(x, A), derived(y, A), base::cat("tick ", t));
  }
  test::ok(x->world->relay->capTicks > 200 && y->world->relay->capTicks == 0, "in x the capture runs");
  test::ok(view(x, B)->objectives[0]->capturingTeam == sim::TeamName::B, "team B sees its own progress");
  // The capture completes: now team A hears it, in x only.
  const auto done =
      until(x, [](base::Ref<sim::PlayerView> v) { return v->events.some([](sim::ViewEvent e) { return e.is<sim::ViewEventObjective>(); }); }, 30);
  test::equal(announcementsOf(done[A]->events, sim::TeamName::A, map())[0]->text, "The enemy took the Relay");
  test::equal(state(x, A)->relay->owner, sim::TeamName::B);
}
}  // namespace cl::client
