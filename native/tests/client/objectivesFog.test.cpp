// The drawn fog with the vision sources of M5 against the core's own vision, at every open cell centre: an own
// Sensor of ESCORT (a vision source that sees into cover), and the Relay's area while the own team holds it (seen
// without a line of sight, except inside cover). The core's rule is systems/vision.ts: `teamSees` for the sources,
// and in `updateVision` the Relay's sight for the holder.
#include "base/test.h"
#include "client/game/fog.h"
#include "client/game/nav.h"
#include "league/content.h"
#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/systems/objectives.h"
#include "sim/systems/step.h"
#include "sim/systems/vision.h"
#include "sim/types.h"
#include "sim/view/view.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"
#include "sim/world/world.h"

namespace cl::client {

namespace {
struct SetupResult {
  base::Ref<sim::MatchContext> ctx;
  base::Ref<sim::World> world;
};
CL_FIELDS(SetupResult, ctx, world);

struct CompareResult {
  double seen;
  double cells;
  base::Array<std::string> mismatches;
  base::Ref<FogField> fog;
};
CL_FIELDS(CompareResult, seen, cells, mismatches, fog);
}  // namespace

static base::Ref<SetupResult> setup();
static base::Ref<sim::Entity> op(base::Ref<sim::World> world, double seat);
static void place(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world, base::Ref<sim::Entity> e, double x, double y);
static void run(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world, double ticks);
static base::Ref<CompareResult> compare(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world, double seat, std::string label);

static base::Ref<league::MatchContent> content() {
  static thread_local const auto value = league::loadContent("district", "4v4");
  return value;
}

static base::Ref<SetupResult> setup() {
  // Both objectives in play from the first second; waves late, so that only the placed units see.
  const auto balance = sim::mergeBalance(content()->balance,
                                         base::JsonObject{{"objectives", base::JsonObject{{"relay", base::JsonObject{{"firstSeconds", 1}}},
                                                                                          {"wrecker", base::JsonObject{{"firstSpawnSeconds", 1}}}}},
                                                          {"drones", base::JsonObject{{"firstWaveSeconds", 100000}}}});
  const auto ctx = sim::createContext(content()->map, balance, content()->mode, content()->pricing);
  const auto world = sim::createWorld(ctx, 5);
  return base::make<SetupResult>({.ctx = ctx, .world = world});
}

static base::Ref<sim::Entity> op(base::Ref<sim::World> world, double seat) {
  return *sim::getEntity(world, world->players[seat]->entityId);
}

static void place(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world, base::Ref<sim::Entity> e, double x, double y) {
  e->x = x;
  e->y = y;
  e->prevX = x;
  e->prevY = y;
  e->path = {};
  e->pathIdx = 0;
  sim::refreshDerived(ctx, world);
}

static void run(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world, double ticks) {
  for (double i = 0; i < ticks; i++) sim::step(ctx, world);
}

/** Every open cell: the client's field against what the core says about a body of the other team standing there. */
static base::Ref<CompareResult> compare(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world, double seat, std::string label) {
  const auto nav = base::create<Nav>(ctx->map, ctx->balance, world->players[seat]->team == 0 ? sim::TeamName::A : sim::TeamName::B);
  const auto fog = base::create<FogField>(
      nav, ctx->map->width, ctx->map->height,
      relayArea(ctx->map,
                ctx->balance->objectives->relay ? base::Opt<base::Array<std::string>>(ctx->balance->objectives->relay->visionTags) : base::none,
                ctx->rules->relay->on));
  const auto view = sim::buildPlayerView(ctx, world, seat);
  fog->compute(view);
  fog->ease(0, true);
  const double team = world->players[seat]->team;
  const auto self = op(world, seat);
  const base::Array<std::string> mismatches;
  double cells = 0;
  double seen = 0;
  for (double j = 0; j < fog->rows; j++) {
    for (double i = 0; i < fog->cols; i++) {
      const double x = i + 0.5;
      const double y = j + 0.5;
      if (!nav->isOpen(x, y)) continue;
      const auto probe = base::make<sim::Entity>(*self);
      probe->x = x;
      probe->y = y;
      probe->kind = sim::EntityKind::operative;
      probe->team = 1 - team;
      probe->coverId = sim::coverAt(ctx->grid, x, y);
      probe->revealed = 0;
      // updateVision: the Relay shows its holder what stands in its area and is not hidden in cover.
      const bool relay = world->relay->owner == team && probe->coverId == -1 && sim::inRelaySight(ctx, x, y);
      const bool core = relay || sim::teamSees(ctx, world, team, probe, ctx->visionReach);
      const bool client = fog->value[j * fog->cols + i] == 1;
      if (client != core && mismatches.length() < 5) mismatches.push(base::cat(label, ": cell (", x, ", ", y, ") client ", client, " core ", core));
      cells++;
      if (core) seen++;
    }
  }
  return base::make<CompareResult>({.seen = seen, .cells = cells, .mismatches = mismatches, .fog = fog});
}

CL_TEST("the fog texture settles and fades again when the view changes") {
  const auto setupResult = setup();
  const auto ctx = setupResult->ctx;
  const auto world = setupResult->world;
  const auto fog = base::create<FogField>(base::create<Nav>(ctx->map, ctx->balance, sim::TeamName::A), ctx->map->width, ctx->map->height);
  const auto view = sim::buildPlayerView(ctx, world, 0);
  fog->compute(view);
  fog->ease(0, true);
  test::ok(fog->bytes.indexOf(200) >= 0, "the view includes a partially lit wall");
  fog->dirty = false;
  fog->compute(view);
  fog->ease(1.0 / 60);
  test::equal(fog->dirty, false);
  const auto copy = base::make<sim::PlayerView>(*view);
  copy->entities = {};
  copy->structures = {};
  fog->compute(copy);
  fog->ease(1.0 / 60);
  test::equal(fog->dirty, true);
  test::ok(base::Array<double>::from(fog->bytes).some([&](double b) { return b > 0 && b < 200; }));
  for (double i = 0; i < 90; i++) fog->ease(1.0 / 60);
  test::ok(base::Array<double>::from(fog->bytes).every([&](double b) { return b == 0; }));
}

CL_TEST("fog: an own Sensor of ESCORT is a vision source that sees into cover, as the core's vision does") {
  const auto setupResult = setup();
  const auto ctx = setupResult->ctx;
  const auto world = setupResult->world;
  run(ctx, world, 30);
  const auto a = op(world, 0);
  // The holder stands next to the cover patch in the middle of the trench (120, 75), outside it.
  place(ctx, world, a, 120, 69);
  sim::dropPickup(ctx, world, "ESCORT", a->x, a->y, 0, -1);
  run(ctx, world, 2);
  test::deepEqual(world->players[0]->buffs.map([&](base::Ref<sim::HeldBuff> b) { return b->name; }), base::Array<std::string>{"ESCORT"},
                  "the holder took the buff");
  run(ctx, world, 30 * 2);
  const auto view = sim::buildPlayerView(ctx, world, 0);
  const auto sensors = view->entities.filter([&](base::Ref<sim::EntityView> e) { return e->kind == sim::EntityViewKind::sensor; });
  test::equal(sensors.length(), 2, "two Sensors in the view");
  test::ok(sensors.every([&](base::Ref<sim::EntityView> s) { return s->detects && s->vision > 0; }), "own Sensors are vision sources that detect");
  const auto r = compare(ctx, world, 0, "ESCORT");
  test::deepEqual(r->mismatches, base::Array<std::string>{});
  // Cover cells in the patch are seen through the Sensors (the holder stands outside the patch).
  const auto patch = ctx->map->cover[18];
  double coverSeen = 0;
  for (double y = base::ceil(patch->y - patch->h / 2); y < patch->y + patch->h / 2; y++) {
    for (double x = base::ceil(patch->x - patch->w / 2); x < patch->x + patch->w / 2; x++) {
      if (sim::coverAt(ctx->grid, x + 0.5, y + 0.5) == 18 && r->fog->value[y * r->fog->cols + x] == 1) coverSeen++;
    }
  }
  test::ok(coverSeen > 0, base::cat("cells of the cover patch seen through the Sensors: ", coverSeen));
  // Without the buff the same place leaves the patch dark (the holder alone does not see into cover).
  const auto plain = setup();
  run(plain->ctx, plain->world, 30);
  place(plain->ctx, plain->world, op(plain->world, 0), 120, 69);
  run(plain->ctx, plain->world, 30 * 2);
  const auto p = compare(plain->ctx, plain->world, 0, "no ESCORT");
  test::deepEqual(p->mismatches, base::Array<std::string>{});
  double plainCover = 0;
  for (double y = base::ceil(patch->y - patch->h / 2); y < patch->y + patch->h / 2; y++) {
    for (double x = base::ceil(patch->x - patch->w / 2); x < patch->x + patch->w / 2; x++) {
      if (sim::coverAt(plain->ctx->grid, x + 0.5, y + 0.5) == 18 && p->fog->value[y * p->fog->cols + x] == 1) plainCover++;
    }
  }
  test::equal(plainCover, 0, "without Sensors nothing of the patch is seen");
}

CL_TEST("fog: the Relay's holder sees its trench and pits without a line of sight, except in cover; the other team does not") {
  const auto setupResult = setup();
  const auto ctx = setupResult->ctx;
  const auto world = setupResult->world;
  run(ctx, world, 31);
  const auto a = op(world, 0);
  place(ctx, world, a, 120, 47);
  run(ctx, world, ctx->rules->relay->captureTicks + 2);
  test::equal(world->relay->owner, 0, "team A holds the Relay");
  // The holder walks home: from now on only the Relay shows the trench.
  place(ctx, world, a, 15, 75);
  run(ctx, world, 3);
  const auto holder = compare(ctx, world, 0, "holder");
  test::deepEqual(holder->mismatches, base::Array<std::string>{});
  test::ok(holder->fog->relayOpen, "the client knows its team holds the Relay");
  const auto at = [&](double x, double y) {
    return holder->fog->value[base::floor(y) * holder->fog->cols + base::floor(x)];
  };
  test::equal(at(120.5, 60.5), 1, "the trench between the pits is open to the holder");
  test::equal(at(120.5, 103.5), 1, "the Wrecker's pit is open to the holder");
  test::equal(at(120.5, 75.5), 0, "the cover patch in the trench stays closed");
  const auto other = compare(ctx, world, 4, "other team");
  test::deepEqual(other->mismatches, base::Array<std::string>{});
  test::equal(other->fog->relayOpen, false);
  test::equal(other->fog->value[60 * other->fog->cols + 120], 0, "the other team does not see the trench");
}

}  // namespace cl::client
