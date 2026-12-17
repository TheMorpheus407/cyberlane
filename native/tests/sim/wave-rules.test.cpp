// The wave rules of content/balance.json (waveRules): programDroneDamageFactor, areaDroneHits, structureSplashRadius
// with structureSplashShare, reinforceFrontShare with reinforceDrones, droneStructureDamageFactor, and
// loneStructureCooldownFactor with guardRange. Every switch is staged once on and once off. Every scene starts from
// a balance with all wave rules off, whatever balance.json ships, and switches on only what the test names. The
// shipped values and determinism with the switches on are checked at the end.
#include <string>
#include <tuple>
#include "base/inexact.h"
#include "base/test.h"
#include "sim/content/data.h"
#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/systems/drones.h"
#include "sim/systems/events.h"
#include "sim/systems/hashState.h"
#include "sim/systems/step.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/world.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

namespace {
struct StageOptions;
struct MixedCrowdResult;
struct LaneCrowdResult;
struct MatchResult;
}  // namespace

static bool near(double a, double b, double eps);
static base::Ref<BalanceData> balanceOff();
static base::Ref<Scene> sceneFrom(base::Ref<BalanceData> balance, base::Ref<StageOptions> options);
static base::Ref<Scene> withRules(base::JsonObject waveRules, base::Ref<StageOptions> options);
static base::Ref<Entity> pinned(base::Ref<Scene> s, double team, double x, double y, DroneType type);
static base::Ref<Entity> turret(base::Ref<Scene> s, double team, double x, double y, DroneType type);
static base::Ref<Entity> neutral(base::Ref<Scene> s, double x, double y);
static base::Array<double> amounts(base::Array<SimEvent> log, base::Ref<Entity> target);
static base::Array<double> amountsFrom(base::Array<SimEvent> log, base::Ref<Entity> target, base::Ref<Entity> attacker);
static base::Array<std::string> ALL_CLASSES();
static base::Ref<ProgramDef> NOVA_ALL();
static base::Ref<MixedCrowdResult> mixedCrowd(base::Ref<Scene> s, double count);
static base::Ref<LaneCrowdResult> laneCrowd(base::Ref<Scene> s, double count);
static double routeLength(base::Array<double> route);
static std::tuple<double, double> pointAt(base::Array<double> route, double arc);
static base::Array<base::Array<std::string>> newDrones(base::Ref<Scene> s, double fromId);
static base::Array<std::string> WAVE();
static base::Record<base::Ref<Entity>> towerCrowd(base::Ref<Scene> s);
static base::Array<double> towerGaps(base::JsonObject waveRules, base::Fn<base::Ref<Entity>(base::Ref<Scene>)> stage);
static base::Ref<Entity> sturdyDrone(base::Ref<Scene> s);
static base::Fn<base::Ref<Entity>(base::Ref<Scene>)> guarded(double dx, bool alive);
static base::Array<double> FAST();
static base::Array<double> NORMAL();
static base::Ref<WaveRulesData> SHIPPED();
static base::JsonObject ALL_ON();
static base::Ref<MatchResult> match(base::Null<base::JsonObject> waveRules, double seed, double ticks);

static bool near(double a, double b, double eps = 1e-9) {
  return base::abs(a - b) <= eps;
}

/**
 * balance.json with every wave rule off, whatever the file ships. reinforceDrones lists every Drone type at 0: a
 * patch can then set any of them, and with no count above 0 it compiles like WAVE_RULES_OFF.
 */
static base::Ref<BalanceData> balanceOff() {
  // Without the standing guard too (operative.guard), as `scene` in helpers.ts stages it.
  const auto shipped = loadBalance();
  const auto balance = base::make<BalanceData>(
      *(shipped->operative->guard.has()
            ? mergeBalance(shipped, base::JsonObject{{"operative", base::JsonObject{{"guard", base::JsonObject{{"leash", 0}}}}}})
            : shipped));
  const auto waves = base::make<WaveRulesData>(*WAVE_RULES_OFF());
  waves->reinforceDrones = {{"melee", 0}, {"ranged", 0}, {"siege", 0}};
  balance->waveRules = waves;
  return balance;
}

namespace {
struct StageOptions {
  /** Drone waves come on their schedule; otherwise the first wave is pushed out of reach. */
  base::Opt<bool> waves = base::none;
  /** Towers and Cores shoot; otherwise their damage is 0. */
  base::Opt<bool> armedStructures = base::none;
  base::Opt<double> seed = base::none;
};
CL_FIELDS(StageOptions, waves, armedStructures, seed);
}  // namespace

/** A scene of the test map from a complete balance, staged like `scene` in helpers.ts. */
static base::Ref<Scene> sceneFrom(base::Ref<BalanceData> balance, base::Ref<StageOptions> options = base::make<StageOptions>({})) {
  const auto staged =
      options->waves.orElse(false) ? balance : mergeBalance(balance, base::JsonObject{{"drones", base::JsonObject{{"firstWaveSeconds", 1000000}}}});
  const auto map = tinyMap();
  const auto mode = base::make<ModeData>({.maps = {map->id}, .teamSize = 2, .windowTicks = 3, .automation = "scripted"});
  const auto ctx = createContext(map, staged, mode);
  const auto world = createWorld(ctx, options->seed.orElse(1));
  if (!options->armedStructures.orElse(false))
    for (const auto& s : world->structures) s->atkDamage = 0;
  return base::make<Scene>({.ctx = ctx, .world = world});
}

/** A scene with every wave rule off except the given ones, which are patched on top (unknown names throw). */
static base::Ref<Scene> withRules(base::JsonObject waveRules, base::Ref<StageOptions> options = base::make<StageOptions>({})) {
  return sceneFrom(mergeBalance(balanceOff(), base::JsonObject{{"waveRules", waveRules}}), options);
}

/** A Drone that stands still and does not attack: a target, not an actor. */
static base::Ref<Entity> pinned(base::Ref<Scene> s, double team, double x, double y, DroneType type = DroneType::melee) {
  const auto d = createDrone(s->ctx, s->world, team, 0, type, x, y);
  d->baseSpeed = 0;
  d->speed = 0;
  d->atkDamage = 0;
  d->baseAtkDamage = 0;
  place(s, d, x, y);
  return d;
}

/** A Drone that stands still but attacks whatever it picks as its target. */
static base::Ref<Entity> turret(base::Ref<Scene> s, double team, double x, double y, DroneType type = DroneType::melee) {
  const auto d = createDrone(s->ctx, s->world, team, 0, type, x, y);
  d->baseSpeed = 0;
  d->speed = 0;
  place(s, d, x, y);
  return d;
}

/** The first member of the test map's camp, alive, pinned and harmless, at the given place. */
static base::Ref<Entity> neutral(base::Ref<Scene> s, double x, double y) {
  const auto camp = s->world->camps[0];
  // No scheduled spawn may put it back at its post during the test.
  camp->respawnTick = -1;
  const auto e = *getEntity(s->world, camp->members[0]);
  e->alive = true;
  e->hp = e->maxHp;
  e->baseSpeed = 0;
  e->speed = 0;
  e->atkDamage = 0;
  e->baseAtkDamage = 0;
  place(s, e, x, y);
  return e;
}

/** Amounts of every damage event on a unit, in order. */
static base::Array<double> amounts(base::Array<SimEvent> log, base::Ref<Entity> target) {
  return damageTo(log, target).map([](base::Ref<DamageToResult> d) { return d->amount; });
}

/** Amounts of the damage events on a unit that came from one attacker. */
static base::Array<double> amountsFrom(base::Array<SimEvent> log, base::Ref<Entity> target, base::Ref<Entity> attacker) {
  return damageTo(log, target)
      .filter([&](base::Ref<DamageToResult> d) { return d->instance->attackerId == attacker->id; })
      .map([](base::Ref<DamageToResult> d) { return d->amount; });
}

static base::Array<std::string> ALL_CLASSES() {
  static thread_local const base::Array<std::string> value{"operative", "drone", "neutral", "structure"};
  return value;
}

/** A nova of 5 m around the owner that reaches every unit class. */
static base::Ref<ProgramDef> NOVA_ALL() {
  static thread_local const auto value = active(
      "nova",
      {base::JsonObject{{"block", "del.nova"}, {"radius", 5}, {"affects", base::toJson(ALL_CLASSES())}, {"effects", base::JsonArray{HIT_50()}}}});
  return value;
}

namespace {
struct MixedCrowdResult {
  base::Array<base::Ref<Entity>> drones;
  base::Ref<Entity> op;
  base::Ref<Entity> stray;
  base::Ref<Entity> tower;
};
CL_FIELDS(MixedCrowdResult, drones, op, stray, tower);
}  // namespace

/**
 * Seat 0 at (45, 18) next to team B's outer Node, with team B's Operative, a neutral and up to four enemy Drones
 * around it. All of them, the Node included, lie inside NOVA_ALL.
 */
static base::Ref<MixedCrowdResult> mixedCrowd(base::Ref<Scene> s, double count) {
  place(s, operative(s, A), 45, 18);
  const auto op = operative(s, B);
  place(s, op, 47, 16.5);
  const auto stray = neutral(s, 45, 15.6);
  const base::Array<base::Array<double>> spots{{43, 17.4}, {43, 18.6}, {41.5, 17.4}, {41.5, 18.6}};
  const auto drones = spots.slice(0, count).map([&](base::Array<double> xy) { return pinned(s, 1, xy[0], xy[1]); });
  return base::make<MixedCrowdResult>({.drones = drones, .op = op, .stray = stray, .tower = structure(s, "B.mid.outer")});
}

namespace {
struct LaneCrowdResult {
  base::Array<base::Ref<Entity>> drones;
  base::Ref<Entity> op;
};
CL_FIELDS(LaneCrowdResult, drones, op);
}  // namespace

/**
 * Seat 0 at (36, 17) aiming along +x, team B's Operative at (41.5, 17) and up to four enemy Drones between them,
 * 1.2 m to 1.5 m apart. A circle of 3 m at (40, 17), a cone of 7 m and 90 degrees, a line area of 7 m by 2 m and
 * a nova of 6 m all reach every one of them.
 */
static base::Ref<LaneCrowdResult> laneCrowd(base::Ref<Scene> s, double count) {
  place(s, operative(s, A), 36, 17);
  const auto op = operative(s, B);
  place(s, op, 41.5, 17);
  const base::Array<base::Array<double>> spots{{38.5, 16.4}, {38.5, 17.6}, {40, 16.4}, {40, 17.6}};
  return base::make<LaneCrowdResult>(
      {.drones = spots.slice(0, count).map([&](base::Array<double> xy) { return pinned(s, 1, xy[0], xy[1]); }), .op = op});
}

/** Length of a route given as a flat list of x, y pairs. */
static double routeLength(base::Array<double> route) {
  double total = 0;
  for (double i = 2; i < route.length(); i += 2) total += base::inexact::hypot(route[i] - route[i - 2], route[i + 1] - route[i - 1]);
  return total;
}

/** The point of a route at the given arc length from its start. */
static std::tuple<double, double> pointAt(base::Array<double> route, double arc) {
  double left = arc;
  for (double i = 2; i < route.length(); i += 2) {
    const double len = base::inexact::hypot(route[i] - route[i - 2], route[i + 1] - route[i - 1]);
    if (left <= len) {
      const double t = len > 0 ? left / len : 0;
      return {route[i - 2] + (route[i] - route[i - 2]) * t, route[i - 1] + (route[i + 1] - route[i - 1]) * t};
    }
    left -= len;
  }
  return {route[route.length() - 2], route[route.length() - 1]};
}

/** Sorted Drone types of the Drones with an id of at least `fromId`, per team. */
static base::Array<base::Array<std::string>> newDrones(base::Ref<Scene> s, double fromId) {
  const auto fresh = s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::drone && e->id >= fromId; });
  return base::Array<double>{0, 1}.map([&](double t) {
    return fresh.filter([&](base::Ref<Entity> e) { return e->team == t; }).map([](base::Ref<Entity> e) { return e->subtype; }).sort();
  });
}

static base::Array<std::string> WAVE() {
  static thread_local const base::Array<std::string> value{"melee", "melee", "melee", "ranged", "ranged", "ranged"};
  return value;
}

// Rule 1: programDroneDamageFactor.

CL_TEST("programDroneDamageFactor: Program damage on Drones is scaled; Operatives, neutrals and structures are not") {
  for (const double factor : base::Array<double>{0.5, 1}) {
    const auto s = withRules({{"programDroneDamageFactor", factor}});
    const auto [drones, op, stray, tower] = *mixedCrowd(s, 1);
    const auto d = drones[0];
    equip(s, A,
          {NOVA_ALL(), active("zap", {base::JsonObject{{"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{HIT_50()}}}})});
    const auto log = cast(s, A, "nova")->log;
    test::deepEqual(amounts(log, d), base::Array<double>{50 * factor}, base::cat("area hit on the Drone, factor ", factor));
    test::deepEqual(amounts(log, op), base::Array<double>{50}, "the Operative takes the full amount");
    test::deepEqual(amounts(log, stray), base::Array<double>{50}, "the neutral takes the full amount");
    test::deepEqual(amounts(log, tower), base::Array<double>{25}, "the structure keeps structureDamageFactor 0.5 and nothing else");
    test::deepEqual(amounts(cast(s, A, "zap", base::make<CastOptions>({.target = d}))->log, d), base::Array<double>{50 * factor},
                    "a targeted hit is scaled the same way");
    // A basic attack is no Program damage.
    orderAttack(s, A, d);
    const auto basics =
        damageTo(runLog(s, 60), d).filter([](base::Ref<DamageToResult> x) { return x->instance->sourceKind == SourceKind::basicAttack; });
    test::ok(basics.length() >= 1, "the Operative's attack landed");
    for (const auto& b : basics) test::equal(b->amount, 50, "the Operative's basic attack is unchanged");
  }
}

// Rule 2: areaDroneHits.

CL_TEST("areaDroneHits: a nova on fewer or as many Drones as hits deals the full amount; the caster's own Drones are not counted") {
  const auto one = withRules({{"areaDroneHits", 2}});
  const auto lone = laneCrowd(one, 1);
  equip(one, A, {active("nova", {base::JsonObject{{"block", "del.nova"}, {"radius", 6}, {"effects", base::JsonArray{HIT_50()}}}})});
  test::deepEqual(amounts(cast(one, A, "nova")->log, lone->drones[0]), base::Array<double>{50}, "one Drone, two hits: full damage");

  const auto s = withRules({{"areaDroneHits", 2}});
  const auto [drones, op] = *laneCrowd(s, 2);
  const base::Array<base::Ref<Entity>> own{pinned(s, 0, 34, 16.4), pinned(s, 0, 34, 17.6)};
  equip(s, A, {active("nova", {base::JsonObject{{"block", "del.nova"}, {"radius", 6}, {"effects", base::JsonArray{HIT_50()}}}})});
  const auto log = cast(s, A, "nova")->log;
  test::deepEqual(drones.map([&](base::Ref<Entity> d) { return amounts(log, d); }), base::Array<base::Array<double>>{{50}, {50}},
                  "two enemy Drones, two hits: full damage although four Drones stand inside");
  test::deepEqual(own.map([&](base::Ref<Entity> d) { return amounts(log, d); }), base::Array<base::Array<double>>{{}, {}},
                  "the caster's own Drones are neither hit nor counted");
  test::deepEqual(amounts(log, op), base::Array<double>{50});
}

CL_TEST("areaDroneHits: a nova on more Drones than hits shares the hits' worth; Operative, neutral and structure take the full amount") {
  for (const double hits : base::Array<double>{2, 1, 0}) {
    const auto s = withRules({{"areaDroneHits", hits}});
    const auto [drones, op, stray, tower] = *mixedCrowd(s, 4);
    equip(s, A, {NOVA_ALL()});
    const auto log = cast(s, A, "nova")->log;
    // Four Drones: 2 hits give each 50 * 2 / 4, 1 hit gives each 50 / 4, and 0 (off) gives each the full 50.
    const double each = hits == 0 ? 50 : (50 * hits) / 4;
    test::deepEqual(drones.map([&](base::Ref<Entity> d) { return amounts(log, d); }),
                    base::Array<base::Array<double>>{{each}, {each}, {each}, {each}}, base::cat("hits ", hits));
    test::deepEqual(amounts(log, op), base::Array<double>{50}, base::cat("hits ", hits, ": the Operative is not counted and takes the full amount"));
    test::deepEqual(amounts(log, stray), base::Array<double>{50}, base::cat("hits ", hits, ": the neutral likewise"));
    test::deepEqual(amounts(log, tower), base::Array<double>{25}, base::cat("hits ", hits, ": the structure takes its usual 0.5"));
  }
}

CL_TEST("areaDroneHits: circle, telegraph, cone and line area share the same way, and are untouched when off") {
  const base::Array<std::tuple<std::string, base::Json, base::Ref<CastOptions>, double>> areas{
      {"del.circle", base::JsonObject{{"block", "del.circle"}, {"range", 9}, {"radius", 3}, {"effects", base::JsonArray{HIT_50()}}},
       base::make<CastOptions>({.x = 40, .y = 17}), 0},
      {"del.circle with a delay (telegraph)",
       base::JsonObject{{"block", "del.circle"}, {"range", 9}, {"radius", 3}, {"delay", 0.5}, {"effects", base::JsonArray{HIT_50()}}},
       base::make<CastOptions>({.x = 40, .y = 17}), 30},
      {"del.cone", base::JsonObject{{"block", "del.cone"}, {"range", 7}, {"angle", 90}, {"effects", base::JsonArray{HIT_50()}}},
       base::make<CastOptions>({.x = 50, .y = 17}), 0},
      {"del.line_area", base::JsonObject{{"block", "del.line_area"}, {"range", 7}, {"width", 2}, {"effects", base::JsonArray{HIT_50()}}},
       base::make<CastOptions>({.x = 50, .y = 17}), 0},
  };
  for (const auto& [name, delivery, aim, after] : areas) {
    for (const double hits : base::Array<double>{2, 0}) {
      const auto s = withRules({{"areaDroneHits", hits}});
      const auto [drones, op] = *laneCrowd(s, 4);
      equip(s, A, {active("area", {delivery})});
      const auto log = cast(s, A, "area", aim, after)->log;
      const double each = hits == 0 ? 50 : 25;
      test::deepEqual(drones.map([&](base::Ref<Entity> d) { return amounts(log, d); }),
                      base::Array<base::Array<double>>{{each}, {each}, {each}, {each}}, base::cat(name, ", hits ", hits));
      test::deepEqual(amounts(log, op), base::Array<double>{50}, base::cat(name, ", hits ", hits, ": the Operative takes the full amount"));
    }
  }
}

CL_TEST("areaDroneHits: every pulse of a zone is one hit, shared among the Drones inside at that pulse") {
  const auto pool = active(
      "pool",
      {base::JsonObject{
          {"block", "del.circle"},
          {"range", 9},
          {"radius", 0.5},
          {"atPoint", base::JsonArray{base::JsonObject{
                          {"block", "wld.zone"}, {"radius", 3}, {"seconds", 1}, {"interval", 0.5}, {"effects", base::JsonArray{HIT_50()}}}}}}});
  const auto s = withRules({{"areaDroneHits", 2}});
  const auto [drones, op] = *laneCrowd(s, 4);
  equip(s, A, {pool});
  // A lifetime of 1 s with pulses every 0.5 s: two pulses, the first at once.
  auto log = cast(s, A, "pool", base::make<CastOptions>({.x = 40, .y = 17}), 7)->log;
  test::deepEqual(drones.map([&](base::Ref<Entity> d) { return amounts(log, d); }), base::Array<base::Array<double>>{{25}, {25}, {25}, {25}},
                  "first pulse: four Drones share two hits");
  test::deepEqual(amounts(log, op), base::Array<double>{50});
  hit(s, drones[3], 9999, operative(s, A));
  log = runLog(s, 30);
  const auto second = drones.slice(0, 3).map([&](base::Ref<Entity> d) { return amounts(log, d); });
  for (const auto& a : second)
    test::ok(a.length() == 1 && near(a[0], (50.0 * 2) / 3), base::cat("second pulse: three Drones share two hits, got ", a.join(",")));
  test::deepEqual(amounts(log, drones[3]), base::Array<double>{}, "the dead Drone is out");
  test::deepEqual(amounts(log, op), base::Array<double>{50});
  test::equal(s->world->entities.filter([](base::Ref<Entity> e) { return e->kind == EntityKind::zone; }).length(), 0,
              "the zone is gone after its two pulses");

  const auto off = withRules({{"areaDroneHits", 0}});
  const auto plain = laneCrowd(off, 4);
  equip(off, A, {pool});
  log = cast(off, A, "pool", base::make<CastOptions>({.x = 40, .y = 17}), 40)->log;
  test::deepEqual(plain->drones.map([&](base::Ref<Entity> d) { return amounts(log, d); }),
                  base::Array<base::Array<double>>{{50, 50}, {50, 50}, {50, 50}, {50, 50}}, "off: every pulse deals the full amount");
}

CL_TEST("areaDroneHits: in an area that touches both sides only enemy Drones count and share; own Drones are left out") {
  const auto nova = active("any", {base::JsonObject{{"block", "del.nova"}, {"radius", 6}, {"side", "any"}, {"effects", base::JsonArray{HIT_50()}}}});
  for (const auto& [enemies, each] : base::Array<std::tuple<double, double>>{{2, 50}, {4, 25}}) {
    const auto s = withRules({{"areaDroneHits", 2}});
    const auto drones = laneCrowd(s, enemies)->drones;
    const base::Array<base::Ref<Entity>> own{pinned(s, 0, 34, 16.4), pinned(s, 0, 34, 17.6)};
    equip(s, A, {nova});
    const auto log = cast(s, A, "any")->log;
    // Two own Drones counted as well would give 50 * 2 / 4 and 50 * 2 / 6.
    test::deepEqual(drones.map([&](base::Ref<Entity> d) { return amounts(log, d); }),
                    drones.map([&](base::Ref<Entity>) { return base::Array<double>{each}; }),
                    base::cat(enemies, " enemy and 2 own Drones, two hits: each enemy Drone takes ", each));
    test::deepEqual(own.map([&](base::Ref<Entity> d) { return amounts(log, d); }), base::Array<base::Array<double>>{{}, {}},
                    "the own Drones are touched but take no damage (no friendly fire)");
  }
}

CL_TEST("areaDroneHits: a nested area inherits the Drone's share and overlapping areas hit each Operative once") {
  // The outer nova takes Drones only; each Drone it hits sets off a nova of 1.5 m around itself that takes
  // Operatives only. Team B's Operative stands within reach of two of the four Drones.
  const auto chain =
      active("chain", {base::JsonObject{{"block", "del.nova"},
                                        {"radius", 6},
                                        {"affects", base::JsonArray{"drone"}},
                                        {"effects", base::JsonArray{HIT_50(), base::JsonObject{{"block", "del.nova"},
                                                                                               {"radius", 1.5},
                                                                                               {"affects", base::JsonArray{"operative"}},
                                                                                               {"effects", base::JsonArray{HIT_50()}}}}}}});
  for (const double hits : base::Array<double>{2, 0}) {
    const auto s = withRules({{"areaDroneHits", hits}});
    const auto [drones, op] = *laneCrowd(s, 4);
    equip(s, A, {chain});
    const auto log = cast(s, A, "chain")->log;
    const double share = hits == 0 ? 1 : 0.5;
    test::deepEqual(drones.map([&](base::Ref<Entity> d) { return amounts(log, d); }),
                    drones.map([&](base::Ref<Entity>) { return base::Array<double>{50 * share}; }), base::cat("hits ", hits, ": the Drones"));
    test::deepEqual(amounts(log, op), base::Array<double>{50 * share},
                    base::cat("hits ", hits, ": overlapping explosions keep the Drone share and apply it once"));
  }
}

CL_TEST("areaDroneHits and programDroneDamageFactor multiply") {
  const auto s = withRules({{"areaDroneHits", 2}, {"programDroneDamageFactor", 0.5}});
  const auto [drones, op] = *laneCrowd(s, 4);
  equip(s, A, {active("nova", {base::JsonObject{{"block", "del.nova"}, {"radius", 6}, {"effects", base::JsonArray{HIT_50()}}}})});
  const auto log = cast(s, A, "nova")->log;
  test::deepEqual(drones.map([&](base::Ref<Entity> d) { return amounts(log, d); }), base::Array<base::Array<double>>{{12.5}, {12.5}, {12.5}, {12.5}},
                  "50 * 2 / 4 * 0.5");
  test::deepEqual(amounts(log, op), base::Array<double>{50});
}

// Rule 3: structureSplashRadius and structureSplashShare.

/**
 * Team A's outer Node at (30, 20) with team B Drones in front of it: the nearest at (36, 20) is the Node's
 * target. Around it: one Drone 2 m away, a ranged Drone 2.6 m away, one 3.25 m away (centre beyond 3 m, edge
 * within), one 3.5 m away (edge beyond 3 m), a Drone of team A 2 m away and team B's Operative 2.1 m away.
 */
static base::Record<base::Ref<Entity>> towerCrowd(base::Ref<Scene> s) {
  const auto op = operative(s, B);
  place(s, op, 34.5, 21.5);
  return {{"tower", structure(s, "A.mid.outer")}, {"primary", pinned(s, 1, 36, 20)},
          {"near", pinned(s, 1, 38, 20)},         {"ranged", pinned(s, 1, 36, 22.6, DroneType::ranged)},
          {"edge", pinned(s, 1, 36, 16.75)},      {"far", pinned(s, 1, 39.5, 20)},
          {"own", pinned(s, 0, 37.2, 21.6)},      {"op", op}};
}

CL_TEST("structureSplashRadius: a tower shot on a Drone also hits that team's other Drones within the radius, for the share") {
  const base::Array<std::tuple<base::JsonObject, double>> cases{{base::JsonObject{{"structureSplashRadius", 3}, {"structureSplashShare", 0.5}}, 70},
                                                                {base::JsonObject{{"structureSplashRadius", 3}}, 140},
                                                                {base::JsonObject{}, 0}};
  for (const auto& [rules, splash] : cases) {
    const auto s = withRules(rules, base::make<StageOptions>({.armedStructures = true}));
    const auto u = towerCrowd(s);
    // The Node fires every 33 ticks; its shot flies 1 m per tick. In 20 ticks exactly one shot lands.
    const auto log = runLog(s, 20);
    const auto label = base::stringify(rules);
    test::equal(u["tower"]->targetId, u["primary"]->id, label);
    test::deepEqual(amounts(log, u["primary"]), base::Array<double>{140}, base::cat(label, ": the target takes the shot"));
    const auto expected = splash > 0 ? base::Array<double>{splash} : base::Array<double>{};
    test::deepEqual(amounts(log, u["near"]), expected, base::cat(label, ": Drone 2 m away"));
    test::deepEqual(amounts(log, u["ranged"]), expected, base::cat(label, ": ranged Drone 2.6 m away"));
    test::deepEqual(amounts(log, u["edge"]), expected, base::cat(label, ": Drone whose edge is within the radius"));
    test::deepEqual(amounts(log, u["far"]), base::Array<double>{}, base::cat(label, ": Drone whose edge is outside the radius"));
    test::deepEqual(amounts(log, u["own"]), base::Array<double>{}, base::cat(label, ": a Drone of the tower's own team"));
    test::deepEqual(amounts(log, u["op"]), base::Array<double>{}, base::cat(label, ": the Operative next to the target"));
    if (splash > 0) test::equal(damageTo(log, u["near"])[0]->instance->sourceKind, SourceKind::structure);
  }
}

CL_TEST("structureSplashRadius: a tower shot on an Operative splashes nothing") {
  const auto s = withRules({{"structureSplashRadius", 3}, {"structureSplashShare", 0.5}}, base::make<StageOptions>({.armedStructures = true}));
  const auto tower = structure(s, "A.mid.outer");
  const auto op = operative(s, B);
  place(s, op, 38.5, 20);
  // 2 m from the Operative, but 10.5 m from the Node: outside its range, so the Operative is the target.
  const auto beside = pinned(s, 1, 40.5, 20);
  const auto log = runLog(s, 20);
  test::equal(tower->targetId, op->id);
  const auto onOp = amounts(log, op);
  test::ok(onOp.length() == 1 && near(onOp[0], (140.0 * 100) / 120), base::cat("the Operative takes the shot after Plating 20: ", onOp.join(",")));
  test::deepEqual(amounts(log, beside), base::Array<double>{}, "the Drone beside it takes nothing");
}

// Rule 4: reinforceFrontShare and reinforceDrones.

CL_TEST("routeProgress: arc length of the nearest point of the route, clamped to its ends") {
  // An L of two legs: 10 m along x, then 10 m along y.
  const base::Array<double> route{0, 0, 10, 0, 10, 10};
  test::equal(routeProgress(route, 5, 0), 5, "on the first leg");
  test::equal(routeProgress(route, 5, 3), 5, "beside the first leg");
  test::equal(routeProgress(route, 10, 4), 14, "on the second leg");
  test::equal(routeProgress(route, 13, 7), 17, "beside the second leg");
  test::equal(routeProgress(route, -3, 1), 0, "before the start");
  test::equal(routeProgress(route, 12, 15), 20, "beyond the end");
  test::equal(routeProgress(route, 8, 2), 8, "equally near to both legs: the earlier one wins");
  test::equal(routeProgress(route, 9, 2), 12, "nearer to the second leg");
}

CL_TEST("reinforceFrontShare: an enemy Drone just past the share of the lane, measured along its own route, reinforces the team") {
  const auto s = withRules({{"reinforceFrontShare", 0.5}, {"reinforceDrones", base::JsonObject{{"melee", 1}, {"ranged", 1}}}});
  const auto route = s->ctx->routes[1][0];
  const double half = routeLength(route) / 2;
  const auto [x0, y0] = pointAt(route, half - 0.5);
  const auto d = pinned(s, 1, x0, y0);
  test::ok(near(routeProgress(route, d->x, d->y), half - 0.5, 1e-6));
  test::equal(reinforced(s->ctx, s->world, 0, 0), false, "half a metre short of the middle");
  const auto [x1, y1] = pointAt(route, half + 0.5);
  place(s, d, x1, y1);
  test::equal(reinforced(s->ctx, s->world, 0, 0), true, "half a metre past the middle");
  test::equal(reinforced(s->ctx, s->world, 1, 0), false, "a team's own Drone does not reinforce it");
  d->alive = false;
  test::equal(reinforced(s->ctx, s->world, 0, 0), false, "a dead Drone does not count");
  // With no extra Drones configured there is nothing to reinforce with, however deep the enemy stands.
  const auto bare = withRules({{"reinforceFrontShare", 0.5}});
  pinned(bare, 1, x1, y1);
  test::equal(reinforced(bare->ctx, bare->world, 0, 0), false, "reinforceDrones all 0");
}

CL_TEST("reinforceFrontShare: the wave created while an enemy Drone is deep carries the extra Drones; shallow or off it does not") {
  const base::JsonObject rules{{"reinforceFrontShare", 0.5}, {"reinforceDrones", base::JsonObject{{"melee", 2}, {"ranged", 0}}}};
  const auto waveWith = [&](base::JsonObject waveRules, double share) {
    const auto s = withRules(waveRules, base::make<StageOptions>({.waves = true}));
    const auto route = s->ctx->routes[1][0];
    const auto [x, y] = pointAt(route, share * routeLength(route));
    pinned(s, 1, x, y);
    const double fromId = s->world->nextId;
    run(s, s->ctx->rules->drones->firstWave + 1);
    test::equal(s->world->lanes[0]->wavesSpawned, 1);
    return newDrones(s, fromId);
  };
  const auto deep = waveWith(rules, 0.75);
  test::deepEqual(deep[0], base::Array<std::string>{"melee", "melee", "melee", "melee", "melee", "ranged", "ranged", "ranged"},
                  "team A gets 2 extra melee and 0 ranged");
  test::deepEqual(deep[1], WAVE(), "team B is not reinforced");
  test::deepEqual(waveWith(rules, 0.25), base::Array<base::Array<std::string>>{WAVE(), WAVE()},
                  "an enemy Drone a quarter down the lane is not deep enough");
  test::deepEqual(waveWith({}, 0.75), base::Array<base::Array<std::string>>{WAVE(), WAVE()}, "off, the deep Drone changes nothing");
  test::deepEqual(waveWith({{"reinforceDrones", base::JsonObject{{"melee", 1}, {"ranged", 1}}}}, 0.75),
                  base::Array<base::Array<std::string>>{WAVE(), WAVE()}, "extra Drones listed but reinforceFrontShare 0: still nothing");
}

CL_TEST("reinforceFrontShare: both teams can be reinforced in the same wave, with the configured types in a fixed order") {
  const auto s = withRules({{"reinforceFrontShare", 0.5}, {"reinforceDrones", base::JsonObject{{"siege", 1}, {"ranged", 0}, {"melee", 1}}}},
                           base::make<StageOptions>({.waves = true}));
  test::deepEqual(s->ctx->rules->reinforce,
                  base::Array<base::Ref<RulesReinforce>>{base::make<RulesReinforce>({.type = DroneType::melee, .count = 1}),
                                                         base::make<RulesReinforce>({.type = DroneType::siege, .count = 1})});
  for (const double team : base::Array<double>{0, 1}) {
    const auto route = s->ctx->routes[team][0];
    const auto [x, y] = pointAt(route, 0.75 * routeLength(route));
    pinned(s, team, x, y);
  }
  const double fromId = s->world->nextId;
  run(s, s->ctx->rules->drones->firstWave + 1);
  const base::Array<std::string> both{"melee", "melee", "melee", "melee", "ranged", "ranged", "ranged", "siege"};
  test::deepEqual(newDrones(s, fromId), base::Array<base::Array<std::string>>{both, both});
}

// Rule 5: droneStructureDamageFactor.

CL_TEST("droneStructureDamageFactor: a Drone's attack on a structure is scaled; on a Drone, and an Operative's attack, are not") {
  for (const double factor : base::Array<double>{0.5, 1}) {
    const auto s = withRules({{"droneStructureDamageFactor", factor}});
    const auto outer = structure(s, "B.mid.outer");
    const auto melee = turret(s, 0, 48.2, 20);
    const auto ranged = turret(s, 0, 44, 21.5, DroneType::ranged);
    // Far from the Node: a team A Drone next to a harmless team B Drone.
    const auto brawler = turret(s, 0, 24, 17);
    const auto victim = pinned(s, 1, 25.2, 17);
    place(s, operative(s, A), 44, 17);
    orderAttack(s, A, outer);
    const auto log = runLog(s, 70);
    const base::Array<std::tuple<std::string, base::Array<double>, double>> checks{
        {"melee Drone on the Node", amountsFrom(log, outer, melee), 12 * factor},
        {"ranged Drone on the Node", amountsFrom(log, outer, ranged), 20 * factor},
        {"Operative on the Node", amountsFrom(log, outer, operative(s, A)), 50},
        {"melee Drone on a Drone", amountsFrom(log, victim, brawler), 12}};
    for (const auto& [what, list, each] : checks) {
      test::ok(list.length() >= 1, base::cat("factor ", factor, ": ", what, " landed at least once"));
      for (const double a : list) test::equal(a, each, base::cat("factor ", factor, ": ", what));
    }
  }
}

// Rule 5b: droneOperativeDamageFactor (balance round 3).

CL_TEST("droneOperativeDamageFactor: a lane Drone's attack on an Operative is scaled; on a Drone it is not") {
  for (const double factor : base::Array<double>{0.75, 1}) {
    const auto s = withRules({{"droneOperativeDamageFactor", factor}});
    const auto melee = turret(s, 1, 40, 17);
    const auto ranged = turret(s, 1, 44, 21, DroneType::ranged);
    const auto target = operative(s, A);
    place(s, target, 40.9, 17);
    const auto brawler = turret(s, 0, 24, 17);
    const auto victim = pinned(s, 1, 25.2, 17);
    const auto log = runLog(s, 70);
    // Before the target's Plating: the factor scales the attack, mitigation follows as for every hit.
    const auto raw = [&](base::Ref<Entity> t, base::Ref<Entity> by) {
      return damageTo(log, t)
          .filter([&](base::Ref<DamageToResult> d) { return d->instance->attackerId == by->id; })
          .map([](base::Ref<DamageToResult> d) { return d->instance->amount; });
    };
    const base::Array<std::tuple<std::string, base::Array<double>, double>> checks{{"melee Drone on an Operative", raw(target, melee), 12 * factor},
                                                                                   {"ranged Drone on an Operative", raw(target, ranged), 20 * factor},
                                                                                   {"melee Drone on a Drone", raw(victim, brawler), 12}};
    for (const auto& [what, list, each] : checks) {
      test::ok(list.length() >= 1, base::cat("factor ", factor, ": ", what, " landed at least once"));
      for (const double a : list) test::ok(base::abs(a - each) < 1e-9, base::cat("factor ", factor, ": ", what, ": ", a, " against ", each));
    }
  }
}

// Rule 6: loneStructureCooldownFactor and guardRange.

/**
 * Team A's outer Node at (30, 20) as the only structure that shoots, with whatever `stage` places in front of it.
 * Runs 120 ticks and returns the ticks between the launches of the Node's shots at `stage`'s target, read from
 * the launch tick that every damage instance carries.
 */
static base::Array<double> towerGaps(base::JsonObject waveRules, base::Fn<base::Ref<Entity>(base::Ref<Scene>)> stage) {
  const auto s = withRules(waveRules);
  const auto tower = structure(s, "A.mid.outer");
  tower->atkDamage = s->ctx->rules->structures[StructureKind::outer]->attack->damage;
  test::equal(tower->atkCooldown, 33, "0.9 attacks per second at 30 ticks per second");
  const auto target = stage(s);
  const auto log = runLog(s, 120);
  test::equal(tower->targetId, target->id, "the Node shoots the staged target");
  const auto ticks = damageTo(log, target)
                         .filter([&](base::Ref<DamageToResult> d) { return d->instance->attackerId == tower->id; })
                         .map([](base::Ref<DamageToResult> d) { return d->instance->tick; });
  return ticks.slice(1).map([&](double t, double i) { return t - ticks[i]; });
}

/** An enemy Drone at (36, 20), 6 m from the Node, that survives every shot of the test. */
static base::Ref<Entity> sturdyDrone(base::Ref<Scene> s) {
  const auto d = pinned(s, 1, 36, 20);
  d->maxHp = 1000000;
  d->hp = d->maxHp;
  return d;
}

/**
 * Stages the sturdy enemy Drone and a Drone of the Node's own team on the lane, `dx` metres from the Node's centre
 * along x (negative towards its own base); the guard's edge is 0.4 m nearer. A dead guard is staged with
 * `alive` false.
 */
static base::Fn<base::Ref<Entity>(base::Ref<Scene>)> guarded(double dx, bool alive = true) {
  return [=](base::Ref<Scene> s) {
    pinned(s, 0, 30 + dx, 20)->alive = alive;
    return sturdyDrone(s);
  };
}

// 33 ticks times 0.5 is 16.5, rounded to 17. In 120 ticks the Node launches 7 shots alone and 4 at its normal rate.
static base::Array<double> FAST() {
  static thread_local const base::Array<double> value{17, 17, 17, 17, 17, 17};
  return value;
}
static base::Array<double> NORMAL() {
  static thread_local const base::Array<double> value{33, 33, 33};
  return value;
}

CL_TEST("loneStructureCooldownFactor: a structure with no own Drone within the guard range shoots Drones faster") {
  const base::JsonObject lone{{"loneStructureCooldownFactor", 0.5}};
  test::deepEqual(towerGaps(lone, sturdyDrone), FAST(), "no own Drone anywhere");
  // Guard range 12 m, centre to edge: a Drone of radius 0.4 counts up to 12.4 m from the Node's centre.
  test::deepEqual(towerGaps(lone, guarded(12.3)), NORMAL(), "an own Drone whose edge is inside the guard range");
  test::deepEqual(towerGaps(lone, guarded(12.5)), FAST(), "an own Drone whose edge is just outside");
  test::deepEqual(towerGaps(lone, guarded(12.3, false)), FAST(), "a dead own Drone does not guard");
  const base::JsonObject short_{{"loneStructureCooldownFactor", 0.5}, {"guardRange", 5}};
  test::deepEqual(towerGaps(short_, guarded(12.3)), FAST(), "guard range 5 m: the Drone at 12.3 m is too far");
  test::deepEqual(towerGaps(short_, guarded(-5.3)), NORMAL(), "guard range 5 m: a Drone 5.3 m away guards");
}

CL_TEST("loneStructureCooldownFactor: shots at an Operative keep their rate; off, nothing changes") {
  const auto atOperative = [&](base::Ref<Scene> s) {
    const auto op = operative(s, B);
    place(s, op, 38.5, 20);
    return op;
  };
  test::deepEqual(towerGaps({{"loneStructureCooldownFactor", 0.5}}, atOperative), NORMAL(), "a lone Node shooting an Operative");
  test::deepEqual(towerGaps({{"loneStructureCooldownFactor", 1}}, sturdyDrone), NORMAL(), "factor 1 with no own Drone near");
  test::deepEqual(towerGaps({}, sturdyDrone), NORMAL(), "every wave rule off");
}

// Defaults.

// balance.json switches on one wave rule, areaDroneHits 1: the provisional recommendation of balance round 1.
// Setting it to 0 switches it off. Every other wave rule ships off.
// Balance round 3: lane Drones deal 85 % to Operatives (at full damage they were a little too strong).
static base::Ref<WaveRulesData> SHIPPED() {
  static thread_local const auto value = [] {
    const auto waves = base::make<WaveRulesData>(*WAVE_RULES_OFF());
    waves->areaDroneHits = 1;
    waves->droneOperativeDamageFactor = 0.85;
    return waves;
  }();
  return value;
}

CL_TEST("defaults: balance.json ships areaDroneHits 1, Drones at 85 % on Operatives and every other wave rule off, and so does every mode") {
  const auto balance = loadBalance();
  const auto map = tinyMap();
  const auto ctx = createContext(map, balance, base::make<ModeData>({.maps = {map->id}, .teamSize = 2, .windowTicks = 3, .automation = "scripted"}));
  test::equal(WAVE_RULES_OFF()->loneStructureCooldownFactor, 1);
  test::equal(WAVE_RULES_OFF()->guardRange, 12);
  const auto shipped = base::make<WaveRulesData>(*ctx->rules->waves);
  shipped->reinforceDrones = {};
  test::deepEqual(shipped, SHIPPED(), "everything but reinforceDrones as shipped");
  test::deepEqual(ctx->rules->waves->reinforceDrones.keys().sort(), base::Array<std::string>{"melee", "ranged", "siege"},
                  "reinforceDrones lists every Drone type, so an override can set any of them");
  test::equal(ctx->rules->waves->reinforceFrontShare, 0, "they stay inert because reinforceFrontShare is 0");
  for (const auto& [id, mode] : loadModes().entries()) {
    const auto waves = compileRules(mergeBalance(balance, base::toJson(mode->balanceOverrides)))->waves;
    const auto copy = base::make<WaveRulesData>(*waves);
    copy->reinforceDrones = {};
    test::deepEqual(copy, SHIPPED(), base::cat("mode ", id));
  }
  const auto off =
      compileRules(mergeBalance(balance, base::JsonObject{{"waveRules", base::JsonObject{{"areaDroneHits", 0}, {"droneOperativeDamageFactor", 1}}}}))
          ->waves;
  const auto copy = base::make<WaveRulesData>(*off);
  copy->reinforceDrones = {};
  test::deepEqual(copy, WAVE_RULES_OFF(), "areaDroneHits 0 and the factor 1 switch the shipped rules off");
}

CL_TEST("defaults: as shipped, one area hit deals one Drone's worth among the enemy Drones it touches") {
  const auto s = scene();
  const auto [drones, op] = *laneCrowd(s, 4);
  equip(s, A, {active("nova", {base::JsonObject{{"block", "del.nova"}, {"radius", 6}, {"effects", base::JsonArray{HIT_50()}}}})});
  const auto log = cast(s, A, "nova")->log;
  test::deepEqual(drones.map([&](base::Ref<Entity> d) { return amounts(log, d); }), base::Array<base::Array<double>>{{12.5}, {12.5}, {12.5}, {12.5}},
                  "50 / 4 each");
  test::deepEqual(amounts(log, op), base::Array<double>{50});
}

CL_TEST("defaults: a balance without the waveRules block compiles to exactly WAVE_RULES_OFF") {
  const auto bare = base::make<BalanceData>(*loadBalance());
  bare->waveRules = base::none;
  const auto rules = compileRules(bare);
  test::deepEqual(rules->waves, WAVE_RULES_OFF());
  test::deepEqual(rules->reinforce, base::Array<base::Ref<RulesReinforce>>{});
  // The compiled rules have their own copy of reinforceDrones.
  rules->waves->reinforceDrones.set("melee", 5);
  test::deepEqual(WAVE_RULES_OFF()->reinforceDrones, base::Record<double>{}, "changing the compiled rules leaves WAVE_RULES_OFF alone");
}

CL_TEST("defaults: mergeBalance refuses unknown wave rules and accepts every Drone type under reinforceDrones") {
  test::throws([&] { mergeBalance(loadBalance(), base::JsonObject{{"waveRules", base::JsonObject{{"areaDroneHit", 1}}}}); },
               R"(override of unknown value balance\.waveRules\.areaDroneHit)");
  test::throws(
      [&] { mergeBalance(loadBalance(), base::JsonObject{{"waveRules", base::JsonObject{{"reinforceDrones", base::JsonObject{{"boss", 1}}}}}}); },
      R"(override of unknown value balance\.waveRules\.reinforceDrones\.boss)");
  // The keys come from balance.json; the counts are all set here.
  const auto patched = mergeBalance(
      loadBalance(),
      base::JsonObject{{"waveRules", base::JsonObject{{"reinforceDrones", base::JsonObject{{"melee", 0}, {"ranged", 0}, {"siege", 1}}}}}});
  test::deepEqual(compileRules(patched)->reinforce,
                  base::Array<base::Ref<RulesReinforce>>{base::make<RulesReinforce>({.type = DroneType::siege, .count = 1})},
                  "siege reinforcement set through an override");
}

// Determinism.

static base::JsonObject ALL_ON() {
  static thread_local const base::JsonObject value{{"programDroneDamageFactor", 0.5},
                                                   {"areaDroneHits", 1},
                                                   {"structureSplashRadius", 3},
                                                   {"structureSplashShare", 0.5},
                                                   {"reinforceFrontShare", 0.5},
                                                   {"reinforceDrones", base::JsonObject{{"melee", 1}, {"ranged", 1}, {"siege", 0}}},
                                                   {"droneStructureDamageFactor", 0.5},
                                                   {"loneStructureCooldownFactor", 0.5},
                                                   {"guardRange", 12}};
  return value;
}

namespace {
struct MatchResult {
  base::Array<std::string> hashes;
  base::Ref<Scene> scene;
};
CL_FIELDS(MatchResult, hashes, scene);
}  // namespace

/**
 * A match on the test map without commands, waves on and structures armed, with every wave rule off except the
 * given ones (all off for null); the state hash every 500 ticks.
 */
static base::Ref<MatchResult> match(base::Null<base::JsonObject> waveRules, double seed, double ticks) {
  const auto s = withRules(waveRules.orElse(base::JsonObject{}), base::make<StageOptions>({.waves = true, .armedStructures = true, .seed = seed}));
  const base::Array<std::string> hashes;
  for (double i = 0; i < ticks; i++) {
    step(s->ctx, s->world);
    if (base::mod(s->world->tick, 500) == 0) hashes.push(hashWorld(s->world));
  }
  return base::make<MatchResult>({.hashes = hashes, .scene = s});
}

CL_TEST("determinism: with the wave rules on, the same seed gives the same hashes; rules that act without players change them") {
  const double seed = 7;
  // Long enough for every rule to act: without players the mirrored waves hold each other in the middle of the
  // lane for minutes, and a front past the middle or a structure without its own Drones comes late (tick 7000).
  const double ticks = 7500;
  const auto first = match(ALL_ON(), seed, ticks);
  const auto second = match(ALL_ON(), seed, ticks);
  test::equal(first->hashes.length(), 15);
  test::deepEqual(first->hashes, second->hashes);
  const auto off = match(base::none, seed, ticks);
  const auto last = [&](base::Array<std::string> h) {
    return h[h.length() - 1];
  };
  test::ok(off->scene->world->structures.some([](base::Ref<Entity> s) { return s->hp < s->maxHp; }),
           "without the rules, Drones reach a structure in this time");
  test::notEqual(last(first->hashes), last(off->hashes), "all switches on");
  for (const auto& rules : base::Array<base::JsonObject>{
           base::JsonObject{{"droneStructureDamageFactor", 0.5}}, base::JsonObject{{"structureSplashRadius", 3}, {"structureSplashShare", 0.5}},
           base::JsonObject{{"reinforceFrontShare", 0.5}, {"reinforceDrones", base::JsonObject{{"melee", 1}, {"ranged", 1}}}},
           base::JsonObject{{"loneStructureCooldownFactor", 0.5}}}) {
    test::notDeepEqual(match(rules, seed, ticks)->hashes, off->hashes, base::stringify(rules));
  }
  // Without Programs in play these two have nothing to act on.
  for (const auto& rules :
       base::Array<base::JsonObject>{base::JsonObject{{"programDroneDamageFactor", 0.5}}, base::JsonObject{{"areaDroneHits", 1}}}) {
    test::deepEqual(match(rules, seed, ticks)->hashes, off->hashes, base::stringify(rules));
  }
}

}  // namespace cl::sim
