// The Drones wait before their first march, on the server as in the rules: the first wave leaves at 30 s
// on District and 26 s on Backstreet (spec v3 section 3). Here every mode and map the menu offers (the server's
// `welcome` list; the quick match is 1v1 against a bot) is played on the real server, one human seat and the
// mode's bots on the test's clock: the human sees no Drone before that time and the first wave event at it,
// counted from the match's first tick.
#include "base/test.h"
#include "server/match.h"
#include "server/server.h"
#include "tests/server/clock.h"
#include "tests/server/helpers.h"

namespace cl::server {

namespace {
struct FirstWaveTickResult {
  double wave;
  bool droneBefore;
  double rule;
};
CL_FIELDS(FirstWaveTickResult, wave, droneBefore, rule);
}  // namespace

static void quiet(std::string);
static base::Record<double> STATED();
static base::Ref<FirstWaveTickResult> firstWaveTick(std::string modeId, std::string mapId);

static void quiet(std::string) {}

static base::Record<double> STATED() {
  static thread_local const base::Record<double> value = {{"district", 30}, {"backstreet", 26}};
  return value;
}

static base::Ref<FirstWaveTickResult> firstWaveTick(std::string modeId, std::string mapId) {
  const auto clock = base::create<ManualClock>();
  base::Null<base::Ref<LiveMatch>> match = base::none;
  const auto server = startServer(base::make<ServerOptions>({
      .port = 0,
      .clock = clock,
      .loading = base::make<LoadingTimesPatch>({.countdownMs = 0}),
      .hooks = base::make<ServerHooks>({.matchStart = [&](base::Ref<Room> /*_room*/, base::Ref<LiveMatch> m) { match = m; }}),
      .log = quiet,
  }));
  base::Ref<FirstWaveTickResult> result;
  try {
    const auto a = connect(server->wsUrl, "Human");
    a->send(json({{"t", "create"}, {"mode", modeId}, {"map", mapId}}));
    a->until([&] { return a->room != base::none; });
    a->send(json({{"t", "start"}}));
    a->until([&] { return a->loading && a->loading->phase == protocol::MatchLoadingPhase::running; }, 30000, "the clock");
    const auto live = match;
    test::ok(live, base::cat("the ", modeId, " match started"));
    bool droneBefore = false;
    for (double s = 0; s < 45; s++) {
      clock->advance(1000);
      const double target = base::floor(live->world->tick / live->ctx->windowTicks) * live->ctx->windowTicks;
      a->until(
          [&] {
            const auto view = a->view();
            return (view ? view->tick : -1) >= target;
          },
          30000, base::cat("views at tick ", target));
      for (const auto& v : a->views) {
        const auto wave = v->events.find([](sim::ViewEvent e) { return e.is<sim::ViewEventWave>(); });
        if (wave.has()) {
          a->close();
          result = base::make<FirstWaveTickResult>(
              {.wave = wave->as<sim::ViewEventWave>()->tick, .droneBefore = droneBefore, .rule = live->ctx->rules->drones->firstWave});
          break;
        }
        if (v->entities.some([](base::Ref<sim::EntityView> e) { return e->kind == sim::EntityViewKind::drone; })) droneBefore = true;
      }
      if (result) break;
      a->views.setLength(0);
    }
    if (!result) throw base::Error(base::cat("no wave in 45 s of ", modeId, " on ", mapId));
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
  return result;
}

CL_TEST("first wave: every mode the menu offers sends its first Drones at the stated time in a real server match") {
  const auto probe = startServer(base::make<ServerOptions>({.port = 0, .clock = base::create<ManualClock>(), .log = quiet}));
  const auto a = connect(probe->wsUrl, "Menu");
  const auto welcome = a->last("welcome");
  const auto menuModes = welcome.isNullish() ? base::Json{} : welcome["modes"];
  const auto modes = menuModes.isNullish() ? base::JsonArray{} : menuModes.asArray();
  a->close();
  probe->close();
  test::ok(modes.length() >= 4, base::cat("the menu offers ", modes.map([](base::Json m) { return m["id"].asString(); }).join(", ")));
  for (const auto& mode : modes) {
    for (const auto& map : mode["maps"].asArray()) {
      const auto r = firstWaveTick(mode["id"].asString(), map.asString());
      test::equal(r->rule, STATED().get(map.asString()).orElse(base::NaN) * 30,
                  base::cat(mode["id"], " on ", map, ": the rules data says ", r->rule / 30, " s"));
      test::equal(r->wave, r->rule, base::cat(mode["id"], " on ", map, ": the first wave left at tick ", r->wave));
      test::equal(r->droneBefore, false, base::cat(mode["id"], " on ", map, ": no Drone before the first wave"));
    }
  }
}

}  // namespace cl::server
