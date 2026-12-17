// The immutable side of a match: map, compiled rules, navigation grid and Drone routes. Built once per match.
#include "sim/context.h"

#include "sim/content/data.h"
#include "sim/content/rules.h"
#include "sim/content/statLimits.h"
#include "sim/pricing/stats.h"
#include "sim/programs/registry.h"
#include "sim/programs/types.h"
#include "sim/programs/validate.h"
#include "sim/world/grid.h"
#include "sim/world/pathfind.h"

namespace cl::sim {

namespace {
struct CompileBuffsResult;
}

static base::Ref<PricingData> defaultPricing();
static base::Ref<CompileBuffsResult> compileBuffs(base::Ref<BalanceData> balance);
static base::Ref<BaseInfo> requireBase(base::Ref<MapData> map, TeamName name);
static base::Null<base::Array<double>> mirrorRoute(base::Ref<Grid> grid, base::Array<double> route);
static bool closeTo(base::Array<double> a, base::Array<double> b);
static base::Array<double> densify(base::Array<double> route);

static base::Ref<PricingData> defaultPricing() {
  static thread_local const auto value = base::fromJson<base::Ref<PricingData>>(base::readJsonFile(base::contentPath("pricing.json")));
  return value;
}

base::Record<double, StructureKind> TIER() {
  static thread_local const base::Record<double, StructureKind> value = {
      {StructureKind::outer, 0}, {StructureKind::middle, 1}, {StructureKind::gate, 2}, {StructureKind::core, 3}};
  return value;
}

/** Distance from the edge of the enemy Core at which a Drone route ends. */
constexpr double ROUTE_END_GAP = 2.5;
// Largest distance between two consecutive points of a Drone route.
constexpr double ROUTE_SPACING = 4;

namespace {
struct CompileBuffsResult {
  base::Record<base::Array<base::Ref<CompiledProgram>>> programs;
  double vision;
};
CL_FIELDS(CompileBuffsResult, programs, vision);
}  // namespace

/** Compiles the Programs of the buffs. A definition the compiler refuses is an error in the content. */
static base::Ref<CompileBuffsResult> compileBuffs(base::Ref<BalanceData> balance) {
  const base::Record<base::Array<base::Ref<CompiledProgram>>> programs;
  double vision = 0;
  for (const auto& name : balance->buffs.keys().sort()) {
    const auto buff = balance->buffs[name];
    if (!buff->implemented) continue;
    const base::Array<base::Ref<CompiledProgram>> list;
    for (const auto& def : buff->programs) {
      const auto r = compileProgram(def, BLOCKS(), balance->programs);
      if (r->program == base::none) throw base::Error(base::cat("balance: buff ", name, ": ", r->errors.join("; ")));
      for (const auto& n : r->program->nodes) {
        if (n->block == "wld.sensor") vision = base::max(vision, n->p["vision"].asNumber());
      }
      list.push(*r->program);
    }
    programs.set(name, list);
  }
  return base::make<CompileBuffsResult>({.programs = programs, .vision = vision});
}

/** content/pricing.json as shipped. A match uses it unless the caller hands in other pricing data. */
base::Ref<PricingData> DEFAULT_PRICING() {
  static thread_local const auto value = defaultPricing();
  return value;
}

double teamIndex(TeamName name) {
  return name == TeamName::A ? 0 : 1;
}

TeamName teamName(double team) {
  return team == 0 ? TeamName::A : TeamName::B;
}

static base::Ref<BaseInfo> requireBase(base::Ref<MapData> map, TeamName name) {
  const auto b = map->bases.find([&](base::Ref<MapBase> x) { return x->team == name; });
  if (!b) throw base::Error(base::cat("map ", map->id, ": no base for team ", base::str(name)));
  // The rules know a base by its home area (healing, shop, sortie); the plaza around it is the world's.
  const double x = b->home.has() ? (*b->home)->x : b->x;
  const double y = b->home.has() ? (*b->home)->y : b->y;
  const double r = b->home.has() ? (*b->home)->r : b->r;
  return base::make<BaseInfo>(
      {.x = x, .y = y, .r = r, .spawns = b->spawns.map([&](base::Ref<Point> p) { return base::make<BaseInfoSpawns>({.x = p->x, .y = p->y}); })});
}

base::Ref<MatchContext> createContext(base::Ref<MapData> map, base::Ref<BalanceData> baseBalance, base::Ref<ModeData> mode,
                                      base::Ref<PricingData> pricing) {
  // The mode may patch the balance; everything downstream (rules, bots, views) uses the patched numbers.
  const auto balance = mergeBalance(baseBalance, base::toJson(mode->balanceOverrides));
  if (!mode->maps.includes(map->id)) throw base::Error(base::cat("mode does not allow map ", map->id));
  if (mode->windowTicks < 1 || mode->teamSize < 1) throw base::Error("mode: windowTicks and teamSize must be positive");
  const auto rules = compileRules(balance);
  const base::Array<base::Ref<BaseInfo>> bases = {requireBase(map, TeamName::A), requireBase(map, TeamName::B)};
  for (const auto& b : bases) {
    if (b->spawns.length() < mode->teamSize) throw base::Error(base::cat("map ", map->id, ": fewer spawn points than seats per team"));
  }
  const auto footprints = map->structures.map(
      [&](base::Ref<MapStructure> s) { return base::make<Footprint>({.x = s->x, .y = s->y, .r = rules->structures[s->kind]->radius}); });
  const auto grid = buildGrid(map, footprints);
  const auto laneIds = map->lanes.map([&](base::Ref<MapLane> l) { return l->id; });
  if (laneIds.length() == 0) throw base::Error(base::cat("map ", map->id, ": no lanes"));

  const auto scratch = createPathScratch(grid);
  const base::Array<base::Array<base::Array<double>>> routes = {{}, {}};
  for (const auto& team : base::Array<double>{0, 1}) {
    const auto enemyCore =
        map->structures.find([&](base::Ref<MapStructure> s) { return s->kind == StructureKind::core && teamIndex(s->team) != team; });
    if (!enemyCore) throw base::Error(base::cat("map ", map->id, ": missing Core"));
    for (const auto& lane : map->lanes) {
      const auto way = lane->route.has() ? *lane->route : lane->waypoints;
      const auto pts = team == 0 ? way.slice() : way.slice().reverse();
      const auto last = pts[pts.length() - 1];
      const double dx = last->x - enemyCore->x;
      const double dy = last->y - enemyCore->y;
      const double d = base::sqrt(dx * dx + dy * dy);
      const double gap = rules->structures[StructureKind::core]->radius + ROUTE_END_GAP;
      if (d > gap) pts.push(base::make<Point>({.x = enemyCore->x + (dx / d) * gap, .y = enemyCore->y + (dy / d) * gap}));
      const base::Array<double> route = {pts[0]->x, pts[0]->y};
      for (double i = 1; i < pts.length(); i++) {
        const double fromX = route[route.length() - 2];
        const double fromY = route[route.length() - 1];
        const auto leg = findPath(grid, scratch, fromX, fromY, pts[i]->x, pts[i]->y);
        if (!leg) throw base::Error(base::cat("map ", map->id, ": lane ", lane->id, " is not walkable between waypoints ", i - 1, " and ", i));
        for (const auto& v : *leg) route.push(v);
      }
      routes[team].push(route);
    }
  }
  // Route points every few metres: a Drone that comes back from a fight then has a point in plain sight ahead
  // and does not need a search to rejoin its route.
  for (const auto& team : base::Array<double>{0, 1}) routes.set(team, routes[team].map(densify));
  // Both maps are mirrored left to right. If the mirror image of team A's route is walkable, team B uses it, so
  // that both teams' Drones walk routes of exactly the same shape and length. Otherwise B keeps its own search.
  for (double lane = 0; lane < routes[0].length(); lane++) {
    const auto mirrored = mirrorRoute(grid, routes[0][lane]);
    if (mirrored && closeTo(*mirrored, routes[1][lane])) routes[1].set(lane, *mirrored);
  }
  const auto buffs = compileBuffs(balance);
  const double droneVision = base::max(rules->drones->types[DroneType::melee]->vision, rules->drones->types[DroneType::ranged]->vision,
                                       rules->drones->types[DroneType::siege]->vision);
  double maxOperativeVision = rules->operative->vision;
  for (const auto& id : rules->augmentIds) {
    const auto a = rules->augments[id];
    if (a->stat == AugmentStat::visionRange) maxOperativeVision = base::max(maxOperativeVision, statLimit(rules, a->stat).orElse(maxOperativeVision));
  }
  const auto sensor = BLOCKS().get("wld.sensor");
  const base::Opt<ParamSpec> sensorVisionParam = sensor ? sensor->params.get("vision") : base::none;
  const double maxSensorVision = sensorVisionParam && sensorVisionParam->is<ParamSpecNumber>() ? sensorVisionParam->as<ParamSpecNumber>()->max : 30;
  const auto buffPrograms = buffs->programs;
  const auto relayArea = rules->relay->on ? map->walkable.filter([&](WalkShape s) { return rules->relay->visionTags.includes(CL_GET(s, tag)); })
                                          : base::Array<WalkShape>{};
  const double visionReach = base::max(maxOperativeVision, maxSensorVision, rules->structures[StructureKind::outer]->vision, droneVision,
                                       rules->wrecker->mech->vision, buffs->vision);
  return base::make<MatchContext>({.map = map,
                                   .balance = balance,
                                   .mode = mode,
                                   .rules = rules,
                                   .grid = grid,
                                   .teamSize = mode->teamSize,
                                   .seats = mode->teamSize * 2,
                                   .windowTicks = mode->windowTicks,
                                   .laneIds = laneIds,
                                   .bases = bases,
                                   .routes = routes,
                                   .pricing = createPriceContext(rules, pricing, mode->windowTicks, mode->teamSize),
                                   .pricingData = pricing,
                                   .buffPrograms = buffPrograms,
                                   .relayArea = relayArea,
                                   .visionReach = visionReach});
}

static base::Null<base::Array<double>> mirrorRoute(base::Ref<Grid> grid, base::Array<double> route) {
  const base::Array<double> out;
  for (double i = 0; i < route.length(); i += 2) out.push(grid->width - route[i], route[i + 1]);
  for (double i = 2; i < out.length(); i += 2) {
    if (!lineClear(grid, grid->free, out[i - 2], out[i - 1], out[i], out[i + 1])) return base::none;
  }
  return out;
}

// True if both routes start and end within a few metres of each other, i.e. they serve the same lane and team.
static bool closeTo(base::Array<double> a, base::Array<double> b) {
  const auto near = [&](double i, double j) {
    return base::abs(a[i] - b[j]) < 4 && base::abs(a[i + 1] - b[j + 1]) < 4;
  };
  return near(0, 0) && near(a.length() - 2, b.length() - 2);
}

static base::Array<double> densify(base::Array<double> route) {
  const base::Array<double> out = {route[0], route[1]};
  for (double i = 2; i < route.length(); i += 2) {
    const double ax = route[i - 2];
    const double ay = route[i - 1];
    const double dx = route[i] - ax;
    const double dy = route[i + 1] - ay;
    const double parts = base::max(1, base::ceil(base::sqrt(dx * dx + dy * dy) / ROUTE_SPACING));
    for (double k = 1; k <= parts; k++) out.push(ax + (dx * k) / parts, ay + (dy * k) / parts);
  }
  return out;
}

}  // namespace cl::sim
