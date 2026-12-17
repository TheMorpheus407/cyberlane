#include "client/game/loading/loadingModel.h"
#include "base/test.h"
#include "league/content.h"
#include "protocol/messages.h"

namespace cl::client {

static base::Ref<protocol::MatchStart> start(double seat);
static base::Ref<protocol::MatchLoading> status(protocol::MatchLoadingPhase phase = protocol::MatchLoadingPhase::loading, double ms = 60000,
                                                base::Array<double> progress = {0, 1, 1, 0}, base::Array<bool> ready = {false, true, true, false});
static base::Ref<LoadParts> parts(LoadBytes bytes = {0, 0, 0}, LoadPartsModels models = {0, 40}, bool sounds = false, bool built = false,
                                  LoadPartsFrames frames = {0, 12}, bool settled = false);

static base::Ref<protocol::MatchStart> start(double seat) {
  const auto c = league::loadContent("backstreet", "2v2");
  return base::make<protocol::MatchStart>(
      {.modeId = "2v2",
       .mapId = "backstreet",
       .seat = seat,
       .team = seat < 2 ? sim::TeamName::A : sim::TeamName::B,
       .tickRate = 30,
       .windowTicks = 3,
       .map = c->map,
       .balance = c->balance,
       .mode = c->mode,
       .roster =
           {
               base::make<protocol::RosterEntry>({0, sim::TeamName::A, "Ann", base::none, protocol::FigureId::hush}),
               base::make<protocol::RosterEntry>({1, sim::TeamName::A, "tank bot", std::string("tank"), protocol::FigureId::lux}),
               base::make<protocol::RosterEntry>({2, sim::TeamName::B, "poke bot", std::string("poke"), protocol::FigureId::oma}),
               base::make<protocol::RosterEntry>({3, sim::TeamName::B, "Ben", base::none, protocol::FigureId::sudo}),
           },
       .pricing = c->pricing,
       .automation = protocol::AutomationLevelName::full});
}

static base::Ref<protocol::MatchLoading> status(protocol::MatchLoadingPhase phase, double ms, base::Array<double> progress, base::Array<bool> ready) {
  return base::make<protocol::MatchLoading>({phase, ms, progress, ready});
}

static base::Ref<LoadParts> parts(LoadBytes bytes, LoadPartsModels models, bool sounds, bool built, LoadPartsFrames frames, bool settled) {
  return base::make<LoadParts>(
      {base::make<LoadBytes>(bytes), base::make<LoadPartsModels>(models), sounds, built, base::make<LoadPartsFrames>(frames), settled});
}

CL_TEST("loading progress: the download by its bytes, then building, drawing and the streamed start view; 1 only at the end") {
  test::equal(loadProgress(parts()), 0);
  test::equal(loadProgress(parts({100, 500, 0})), 0.09);
  test::equal(loadProgress(parts({0, 0, 300}, {20, 40})), 0.575, "a kept copy counts as arrived");
  test::equal(loadProgress(parts({10, 500, 0}, {40, 40}, true)), 0.75, "every model built: the download is complete");
  const auto almost = parts({}, {40, 40}, true, true, {12, 12});
  test::ok(loadProgress(almost) < 1, "the streamed parts of the start view are still loading");
  const auto copy = base::make<LoadParts>(*almost);
  copy->settled = true;
  test::equal(loadProgress(copy), 1);
  test::equal(loadProgress(parts({}, {0, 0})), 0.7, "a client without world or figures has nothing to wait for there");
}

CL_TEST("loading detail: megabytes downloaded of announced, the rate, what came from this computer, the models built") {
  test::equal(loadDetail(parts({312e6, 540e6, 0}, {41, 76}), 24e6), "Downloading 312 of 540 MB · 24 MB/s · building 41 of 76 models");
  test::equal(loadDetail(parts({5e6, 8e6, 2.5e6}, {3, 9}), 0), "Downloading 5.0 of 8.0 MB · 2.5 MB from this computer · building 3 of 9 models");
  test::equal(loadDetail(parts({0, 0, 120e6}, {10, 76}), 0), "Loading from this computer · 120 MB · building 10 of 76 models");
  test::equal(loadDetail(parts({}, {0, 76}), 0), "Starting the downloads · building 0 of 76 models");
  test::equal(loadDetail(parts({}, {76, 76}), 0), "Drawing the match");
}

CL_TEST("loading screen: own team first, bots ready at once, the own progress live, the others' as the server tells") {
  const auto s = loadingScreen(start(3), status(protocol::MatchLoadingPhase::loading, 60000, {0.42, 1, 1, 0}), 0,
                               base::make<OwnLoading>({0.256, false, "Downloading 12 of 40 MB"}), 0);
  test::equal(s->visible, true);
  test::equal(s->mapId, "backstreet");
  test::equal(s->map, "Backstreet");
  test::equal(s->mode, "2 vs 2");
  test::deepEqual(s->teams.map([&](base::Ref<LoadingTeam> t) { return base::Array<std::string>{base::str(t->team), t->title}; }),
                  base::Array<base::Array<std::string>>{{"B", "Your team"}, {"A", "Enemy team"}});
  test::deepEqual(s->teams[0]->seats.map([&](base::Ref<LoadingSeat> x) {
    return base::Array<base::Json>{x->name, base::str(x->figure), base::str(x->state), x->label, x->you};
  }),
                  base::Array<base::Array<base::Json>>{{"poke bot", "oma", "bot", "Bot", false}, {"Ben", "sudo", "loading", "25 %", true}});
  test::deepEqual(s->teams[1]->seats.map([&](base::Ref<LoadingSeat> x) { return base::Array<std::string>{x->name, x->label}; }),
                  base::Array<base::Array<std::string>>{{"Ann", "42 %"}, {"tank bot", "Bot"}});
  test::equal(s->status, "25 % · Downloading 12 of 40 MB");
  test::equal(s->countdown, base::none);
}

CL_TEST("loading screen: ready and waiting for the others, then the countdown over the match, then nothing") {
  const auto m = start(0);
  const auto waiting = loadingScreen(m, status(protocol::MatchLoadingPhase::loading, 30000, {1, 1, 1, 0.5}, {true, true, true, false}), 1000,
                                     base::make<OwnLoading>({1, true, "Ready"}), 5400);
  test::equal(waiting->visible, true, "the screen stays until the others are in");
  test::equal(waiting->status, "Waiting for 1 player · the match starts at the latest in 26 s");
  const auto countdown = status(protocol::MatchLoadingPhase::countdown, 3000, {1, 1, 1, 1}, {true, true, true, true});
  const auto shown = loadingScreen(m, countdown, 10000, base::make<OwnLoading>({1, true, "Ready"}), 10100);
  test::equal(shown->visible, false);
  test::equal(shown->countdown, 3);
  test::equal(loadingScreen(m, countdown, 10000, base::make<OwnLoading>({1, true, "Ready"}), 12500)->countdown, 1);
  test::equal(loadingScreen(m, countdown, 10000, base::make<OwnLoading>({1, true, "Ready"}), 13000)->countdown, base::none);
  test::equal(loadingScreen(m, status(protocol::MatchLoadingPhase::running, 0), 13000, base::make<OwnLoading>({1, true, "Ready"}), 13050)->countdown,
              base::none);
}

CL_TEST("loading screen: after the time limit a player still loading is shown joining late, and so is the own late join") {
  const auto m = start(0);
  const auto late = status(protocol::MatchLoadingPhase::countdown, 3000, {1, 1, 1, 0.61}, {true, true, true, false});
  const auto other = loadingScreen(m, late, 0, base::make<OwnLoading>({1, true, "Ready"}), 0);
  test::deepEqual(other->teams[1]->seats.find([&](base::Ref<LoadingSeat> x) { return x->name == "Ben"; }),
                  base::make<LoadingSeat>({3, "Ben", protocol::FigureId::sudo, false, LoadingSeatState::late, 61, "Joins late · 61 %"}));
  const auto own =
      loadingScreen(start(3), status(protocol::MatchLoadingPhase::running, 0), 0, base::make<OwnLoading>({0.7, false, "Drawing the match"}), 0);
  test::equal(own->visible, true, "the screen stays until the own client has loaded");
  test::equal(own->status, "The match has started · you join when loaded · Drawing the match");
  test::equal(own->countdown, base::none);
  test::equal(loadingScreen(start(3), status(protocol::MatchLoadingPhase::running, 0), 0, base::make<OwnLoading>({1, true, "Ready"}), 0)->visible,
              false);
}

}  // namespace cl::client
