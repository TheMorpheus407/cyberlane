// Shared test fixtures: the real content files, a small hand-made map for staged situations, and helpers to
// place units and to run windows.
#include "tests/sim/helpers.h"

#include "sim/content/rules.h"
#include "sim/systems/damage.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "sim/world/entity.h"
#include "sim/world/world.h"

namespace cl::sim {

template <typename T>
static T readJson(base::Array<std::string> parts);

static const std::string CONTENT = base::contentPath("");

template <typename T>
static T readJson(base::Array<std::string> parts) {
  return base::parse<T>(base::readTextFile(base::cat(CONTENT, "/", parts.join("/"))));
}

base::Ref<BalanceData> loadBalance() {
  return readJson<base::Ref<BalanceData>>({"balance.json"});
}

base::Ref<MapData> loadMap(std::string id) {
  return readJson<base::Ref<MapData>>({"maps", base::cat(id, ".json")});
}

base::Record<base::Ref<ModeData>> loadModes() {
  return readJson<base::Record<base::Ref<ModeData>>>({"modes.json"});
}

/**
 * A small test map, 80 m by 40 m. One lane along y = 20 (12 m wide) between two bases, an alley above it
 * (y = 6) that is joined to the lane at x = 34 and x = 46 and separated from it by a wall in between, a cover
 * patch at (40, 24) and one camp of strays at (40, 6). Structures per team: Core, Gate, outer Node.
 */
base::Ref<MapData> tinyMap() {
  return base::make<MapData>(
      {
          .id = "tiny",
          .name = "Tiny",
          .layout = "test",
          .metresPerPixel = 0.1,
          .width = 80,
          .height = 40,
          .walkable =
              {
                  base::make<CapsuleShape>({.shape = WalkShapeTag::capsule, .tag = "lane", .ax = 10, .ay = 20, .bx = 70, .by = 20, .r = 6}),
                  base::make<DiscShape>({.shape = WalkShapeTag::disc, .tag = "base", .x = 10, .y = 20, .r = 8}),
                  base::make<DiscShape>({.shape = WalkShapeTag::disc, .tag = "base", .x = 70, .y = 20, .r = 8}),
                  base::make<CapsuleShape>({.shape = WalkShapeTag::capsule, .tag = "alley", .ax = 34, .ay = 6, .bx = 46, .by = 6, .r = 2.5}),
                  base::make<CapsuleShape>({.shape = WalkShapeTag::capsule, .tag = "alley", .ax = 34, .ay = 6, .bx = 34, .by = 16, .r = 2.5}),
                  base::make<CapsuleShape>({.shape = WalkShapeTag::capsule, .tag = "alley", .ax = 46, .ay = 6, .bx = 46, .by = 16, .r = 2.5}),
              },
          .bases =
              {
                  base::make<MapBase>({.team = TeamName::A,
                                       .x = 10,
                                       .y = 20,
                                       .r = 8,
                                       .spawns = {base::make<Point>({.x = 6, .y = 18}), base::make<Point>({.x = 6, .y = 22})}}),
                  base::make<MapBase>({.team = TeamName::B,
                                       .x = 70,
                                       .y = 20,
                                       .r = 8,
                                       .spawns = {base::make<Point>({.x = 74, .y = 18}), base::make<Point>({.x = 74, .y = 22})}}),
              },
          .lanes =
              {
                  base::make<MapLane>({.id = "mid", .waypoints = {base::make<Point>({.x = 14, .y = 20}), base::make<Point>({.x = 66, .y = 20})}}),
              },
          .structures =
              {
                  base::make<MapStructure>({.id = "A.core", .team = TeamName::A, .lane = base::none, .kind = StructureKind::core, .x = 10, .y = 20}),
                  base::make<MapStructure>({.id = "A.mid.gate", .team = TeamName::A, .lane = "mid", .kind = StructureKind::gate, .x = 20, .y = 20}),
                  base::make<MapStructure>({.id = "A.mid.outer", .team = TeamName::A, .lane = "mid", .kind = StructureKind::outer, .x = 30, .y = 20}),
                  base::make<MapStructure>({.id = "B.core", .team = TeamName::B, .lane = base::none, .kind = StructureKind::core, .x = 70, .y = 20}),
                  base::make<MapStructure>({.id = "B.mid.gate", .team = TeamName::B, .lane = "mid", .kind = StructureKind::gate, .x = 60, .y = 20}),
                  base::make<MapStructure>({.id = "B.mid.outer", .team = TeamName::B, .lane = "mid", .kind = StructureKind::outer, .x = 50, .y = 20}),
              },
          .camps =
              {
                  base::make<MapCamp>(
                      {.id = "A.strays.1", .type = "strays", .side = TeamName::A, .half = "top", .buff = base::none, .x = 40, .y = 6}),
              },
          .objectives = {},
          .cover =
              {
                  base::make<MapCover>({.id = 0, .x = 40, .y = 24, .w = 6, .h = 3}),
              },
      });
}

base::Ref<Scene> scene(base::Ref<SceneOptions> options) {
  const auto map = options->map.has() ? *options->map : tinyMap();
  // Staged effect fixtures change builds instantly. Sale-lock checks opt in with match balance.
  auto balance = mergeBalance(loadBalance(), base::JsonObject{{"credits", base::JsonObject{{"usedProgramLockSeconds", 0}}}});
  if (!options->waves.orElse(false)) balance = mergeBalance(balance, base::JsonObject{{"drones", base::JsonObject{{"firstWaveSeconds", 1000000}}}});
  if (balance->innateUplink.has())
    balance = mergeBalance(balance, base::JsonObject{{"innateUplink", base::JsonObject{{"enabled", options->uplink.orElse(false)}}}});
  if (balance->base_->sortie.has() && !options->sortie.orElse(false)) {
    balance = mergeBalance(balance, base::JsonObject{{"base", base::JsonObject{{"sortie", base::JsonObject{{"seconds", 0}}}}}});
  }
  if (balance->operative->guard.has() && !options->guard.orElse(false)) {
    balance = mergeBalance(balance, base::JsonObject{{"operative", base::JsonObject{{"guard", base::JsonObject{{"leash", 0}}}}}});
  }
  if (options->balance) balance = mergeBalance(balance, *options->balance);
  const auto mode = base::make<ModeData>({
      .maps = {map->id},
      .teamSize = options->teamSize.orElse(2),
      .windowTicks = options->windowTicks.orElse(3),
      .automation = "scripted",
  });
  const auto ctx = createContext(map, balance, mode);
  const auto world = createWorld(ctx, 1);
  if (!options->armedStructures.orElse(false)) {
    for (const auto& s : world->structures) s->atkDamage = 0;
  }
  return base::make<Scene>({.ctx = ctx, .world = world});
}

base::Ref<Entity> operative(base::Ref<Scene> s, double seat) {
  return *getEntity(s->world, s->world->players[seat]->entityId);
}

base::Ref<Entity> structure(base::Ref<Scene> s, std::string mapId) {
  const double i = s->ctx->map->structures.findIndex([&](base::Ref<MapStructure> d) { return d->id == mapId; });
  if (i < 0) throw base::Error("no structure " + mapId);
  return s->world->structures[i];
}

/** Puts an entity at a position, standing still, and refreshes vision. */
void place(base::Ref<Scene> s, base::Ref<Entity> e, double x, double y) {
  e->x = x;
  e->y = y;
  e->prevX = x;
  e->prevY = y;
  e->path = {};
  e->pathIdx = 0;
  refreshDerived(s->ctx, s->world);
}

/** Parks every Operative far apart in its own base unless a test places it elsewhere. */
void run(base::Ref<Scene> s, double ticks) {
  for (double i = 0; i < ticks; i++) step(s->ctx, s->world);
}

/** Submits a command and returns whether it was accepted into the buffer. */
bool send(base::Ref<Scene> s, double seat, Command cmd) {
  return submitCommand(s->ctx, s->world, seat, base::toJson(cmd)) != base::none;
}

/** Runs until the next window boundary has been passed, so that buffered commands have been applied. */
void runUntilApplied(base::Ref<Scene> s) {
  for (double i = 0; i < 4 * s->ctx->windowTicks && s->world->commandBuffer.length() > 0; i++) step(s->ctx, s->world);
  if (s->world->commandBuffer.length() > 0) throw base::Error("commands were not applied");
}

double seconds(base::Ref<Scene> s, double n) {
  return base::round(n * s->ctx->rules->tickRate);
}

// Deals damage to an entity as if `attacker` had hit it; the death, if any, is resolved by the next step.
void hit(base::Ref<Scene> s, base::Ref<Entity> target, double amount, base::Ref<Entity> attacker, DamageType type, base::Opt<SourceKind> sourceKind) {
  applyDamage(s->ctx, s->world, target,
              base::make<DamageInstance>({
                  .targetId = target->id,
                  .amount = amount,
                  .type = type,
                  .sourceKind = sourceKind.has() ? *sourceKind
                                                 : (attacker->kind == EntityKind::operative ? SourceKind::basicAttack
                                                    : attacker->kind == EntityKind::drone   ? SourceKind::drone
                                                                                            : SourceKind::structure),
                  .attackerId = attacker->id,
                  .attackerTeam = attacker->team,
                  .attackerSeat = attacker->seat,
                  .programId = base::none,
                  .tick = s->world->tick,
              }));
}

base::Ref<PlayerView> view(base::Ref<Scene> s, double seat) {
  return buildPlayerView(s->ctx, s->world, seat);
}

// Handle under which `e` appears in the views of the team of `seat`; 0 if that team has never seen it.
double aliasFor(base::Ref<Scene> s, double seat, base::Ref<Entity> e) {
  return e->alias[s->world->players[seat]->team];
}

// Sends an attack command from `seat` against `target` and runs until it has been applied.
void orderAttack(base::Ref<Scene> s, double seat, base::Ref<Entity> target, bool allowOwn) {
  const Command cmd = allowOwn ? base::make<CommandAttack>({.target = aliasFor(s, seat, target), .allowOwn = true})
                               : base::make<CommandAttack>({.target = aliasFor(s, seat, target)});
  if (!send(s, seat, cmd)) throw base::Error("attack command was not accepted");
  runUntilApplied(s);
}

// Private events of a seat in the current window, by type.
base::Array<base::Record<base::Json>> privateEvents(base::Ref<Scene> s, double seat, std::string type) {
  return s->world->seatEvents[seat].filter([&](ViewEvent e) { return base::str(CL_GET(e, type)) == type; }).map([&](ViewEvent e) {
    return base::toJson(e).asObject();
  });
}

}  // namespace cl::sim
