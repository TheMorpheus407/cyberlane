#include <filesystem>
#include <string>

#include "base/test.h"
#include "bots/index.h"
#include "league/content.h"
#include "league/host.h"
#include "league/log.h"
#include "league/replay.h"
#include "protocol/snapshot.h"
#include "server/match.h"
#include "server/random.h"
#include "server/server.h"
#include "sim/view/types.h"
#include "tests/server/clock.h"
#include "tests/server/helpers.h"

namespace cl::server {

static void quiet(std::string);
static base::Array<double> windowTicks(double from, double to);
static void playUntil(base::Ref<ManualClock> clock, base::Ref<LiveMatch> live, base::Ref<TestClient> a, base::Fn<bool()> pred, double seconds,
                      std::string what);

static std::string tmpdir() {
  return std::filesystem::temp_directory_path().string();
}

static std::string mkdtempSync(std::string prefix) {
  std::string path;
  do {
    path = prefix + randomToken(6);
  } while (!std::filesystem::create_directory(path));
  return path;
}

static void rmSync(std::string path) {
  std::filesystem::remove_all(path);
}

static void quiet(std::string) {}

// The pace against the machine's real clock (30 ticks and 10 views a second) is measured by `npm run perf` on a quiet
// machine. Here the match clock is the test's own: what the loop does at a given time, whatever the machine's load.
static constexpr double TICK_MS = 1000.0 / 30;

/** Ticks of the consecutive windows from `from` to `to`, both included. */
static base::Array<double> windowTicks(double from, double to) {
  const base::Array<double> ticks;
  for (double i = 0; i < base::floor((to - from) / 3 + 1); i++) ticks.push(from + 3 * i);
  return ticks;
}

CL_TEST("tick: one tick per 1/30 s of the match clock, one view per command window, in order") {
  const auto clock = base::create<ManualClock>();
  base::Null<base::Ref<LiveMatch>> match = base::none;
  const auto server = startServer(base::make<ServerOptions>({
      .port = 0,
      .clock = clock,
      .loading = base::make<LoadingTimesPatch>({.countdownMs = 0}),
      .hooks = base::make<ServerHooks>({.matchStart = [&](base::Ref<Room>, base::Ref<LiveMatch> m) { match = m; }}),
      .log = quiet,
  }));
  try {
    const auto a = connect(server->wsUrl);
    a->send(json({{"t", "create"}, {"mode", "4v4"}, {"map", "district"}}));
    a->until([&] { return a->room != base::none; });
    a->send(json({{"t", "start"}}));
    a->until([&] { return a->loading && a->loading->phase == protocol::MatchLoadingPhase::running; }, 30000, "the clock");
    const auto live = match;
    test::ok(live, "the match started");
    test::equal(a->flush(), 0, "the clock stands still: no tick without it");
    test::deepEqual(a->views.map([](auto v) { return v->tick; }), base::Array<double>{0}, "the start sends the view of window 0");

    // Two seconds of the match clock (and half a tick, to stay clear of the boundary): 60 ticks, a view at every
    // third, each once, in order.
    clock->advance(2000 + TICK_MS / 2);
    test::equal(live->world->tick, 60);
    test::equal(a->flush(), 60);
    test::deepEqual(a->views.map([](auto v) { return v->tick; }), windowTicks(0, 60));
    test::deepEqual(a->views.map([](auto v) { return v->window; }), windowTicks(0, 60).map([](double t) { return t / 3; }),
                    "the window number of every view");
    test::equal(live->stats->windows, 21);

    // Just short of the next tick nothing happens; past it, one tick; the window's view comes with its third tick.
    clock->advance(TICK_MS / 2 - 1);
    test::equal(live->world->tick, 60);
    clock->advance(2);
    test::equal(live->world->tick, 61);
    clock->advance(TICK_MS);
    test::equal(live->world->tick, 62);
    test::equal(a->flush(), 62);
    test::equal(a->view()->tick, 60, "no view inside a window");
    clock->advance(TICK_MS);
    test::equal(a->flush(), 63);
    test::deepEqual(a->views.map([](auto v) { return v->tick; }), windowTicks(0, 63));
    test::equal(live->stats->lateResets, 0);
    a->close();
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

CL_TEST("tick: a stalled process catches up four ticks at a time, and a backlog over 250 ms is dropped") {
  const auto clock = base::create<ManualClock>();
  base::Null<base::Ref<LiveMatch>> match = base::none;
  const auto server = startServer(base::make<ServerOptions>({
      .port = 0,
      .clock = clock,
      .loading = base::make<LoadingTimesPatch>({.countdownMs = 0}),
      .hooks = base::make<ServerHooks>({.matchStart = [&](base::Ref<Room>, base::Ref<LiveMatch> m) { match = m; }}),
      .log = quiet,
  }));
  try {
    const auto a = connect(server->wsUrl);
    a->send(json({{"t", "create"}, {"mode", "1v1"}, {"map", "backstreet"}}));
    a->until([&] { return a->room != base::none; });
    a->send(json({{"t", "start"}}));
    a->until([&] { return a->loading && a->loading->phase == protocol::MatchLoadingPhase::running; }, 30000, "the clock");
    const auto live = match;
    test::ok(live, "the match started");

    // (Times stay clear of the tick boundaries at multiples of 33.3 ms.)
    // Nothing ran for 110 ms: the three ticks that fell due are made up at once.
    clock->stall(110);
    test::equal(live->world->tick, 3);
    // 200 ms more: six ticks are due; four at once, the other two right after (the loop schedules itself at once).
    clock->stall(200);
    test::equal(live->world->tick, 9);
    test::equal(live->stats->lateResets, 0);
    // A second more: four ticks, then the backlog is dropped and the clock counts on from now.
    clock->stall(1000);
    test::equal(live->world->tick, 13);
    test::equal(live->stats->lateResets, 1);
    clock->advance(TICK_MS + 1);
    test::equal(live->world->tick, 14);
    clock->advance(1000);
    test::equal(live->world->tick, 44);
    test::equal(live->stats->lateResets, 1);
    // Whatever the pace, the client gets the view of every window once, in order.
    test::equal(a->flush(), 44);
    test::deepEqual(a->views.map([](auto v) { return v->tick; }), windowTicks(0, 42));
    a->close();
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

/**
 * Moves the test's match clock a second at a time until `pred` holds for what the client has received; fails after
 * `seconds` seconds of match time with `what`. Waits on the server's streamed views instead of pinging every
 * simulated second, because a ManualClock match runs hundreds of times faster than real time and would otherwise
 * exhaust the connection's real-time message rate limit.
 */
static void playUntil(base::Ref<ManualClock> clock, base::Ref<LiveMatch> live, base::Ref<TestClient> a, base::Fn<bool()> pred, double seconds,
                      std::string what) {
  const double step = live->ctx->windowTicks;
  for (double s = 0; !pred(); s++) {
    if (s >= seconds) throw base::Error(base::cat("no ", what, " within ", seconds, " s of match time"));
    clock->advance(1000);
    // A match that ended between two window boundaries sends one last view of its final tick: wait for that one.
    const double targetTick = live->winnerName() != base::none ? live->world->tick : base::floor(live->world->tick / step) * step;
    a->until(
        [&] {
          const auto view = a->view();
          return (view ? view->tick : -1) >= targetTick || (view && view->winner != base::none);
        },
        30000, base::cat("views at tick ", targetTick));
  }
}

CL_TEST("match: a human against a bot plays to a destroyed Core; acks, final view, and the log replays exactly") {
  const std::string logDir = mkdtempSync(league::joinPath(tmpdir(), "cyberlane-server-"));
  // The match clock is the test's: the match runs as fast as the machine allows, and how long that takes does not
  // matter (at 120 times real time with a 60 s deadline a loaded machine came within 5 s of failing).
  const auto clock = base::create<ManualClock>();
  base::Null<base::Ref<LiveMatch>> match = base::none;
  const auto server = startServer(base::make<ServerOptions>({
      .port = 0,
      .clock = clock,
      .loading = base::make<LoadingTimesPatch>({.countdownMs = 0}),
      .logDir = base::Null<std::string>(logDir),
      .hooks = base::make<ServerHooks>({.matchStart = [&](base::Ref<Room>, base::Ref<LiveMatch> m) { match = m; }}),
      .seed = 4242,
      .log = quiet,
  }));
  try {
    const auto a = connect(server->wsUrl, "Idle");
    a->send(json({{"t", "create"}, {"mode", "1v1"}, {"map", "backstreet"}}));
    a->until([&] { return a->room != base::none; });
    a->send(json({{"t", "start"}}));
    a->until([&] { return a->loading && a->loading->phase == protocol::MatchLoadingPhase::running; }, 30000, "the clock");
    const auto live = match;
    test::ok(live, "the match started");
    // A few commands of every kind, including ones the core refuses, then the human stands in the base.
    const double n1 = a->cmd(json({{"type", "move"}, {"x", 60}, {"y", 42}}));
    const double n2 = a->cmd(json({{"type", "attack"}, {"target", 999}}));
    const double n3 = a->cmd(json({{"type", "commit"}, {"build", json({{"augments", json({{"weapon", 1}})}})}}));
    const double n4 = a->cmd(json({{"type", "stop"}}));
    a->until([&] { return a->count("ack") >= 4; }, 30000, "acks");
    const auto acks = a->received.filter([](auto r) { return r->msg["t"] == "ack"; }).map([](auto r) { return r->msg; });
    test::deepEqual(acks.map([](base::Json x) { return x["n"].asNumber(); }), base::Array<double>{n1, n2, n3, n4});
    for (const auto& ack : acks) test::ok(ack["w"].asNumber() >= 0 && ack["q"].asNumber() >= 0);
    playUntil(
        clock, *live, a,
        [&] {
          return a->views.some([](auto v) {
            return v->events.some([](sim::ViewEvent e) {
              const auto rejected = e.tryAs<sim::ViewEventRejected>();
              return rejected && rejected->reason == "notVisible";
            });
          });
        },
        5, "rejection of a made-up handle");
    playUntil(clock, *live, a, [&] { return a->view() && a->view()->winner != base::none; }, 90 * 60, "end of the match");
    const auto last = *a->view();
    test::equal(last->winner, sim::TeamViewWinner::B, "the bot beats a player who stands still");
    test::ok(last->events.some([](sim::ViewEvent e) { return e.is<sim::ViewEventMatchEnd>(); }));
    a->until([&] { return a->room && a->room->state == protocol::RoomInfoState::lobby && a->room->lastWinner == protocol::RoomInfoLastWinner::B; },
             5000, "room back in the lobby");

    const auto files = base::readDir(logDir).filter([](std::string f) { return base::endsWith(f, ".log.jsonl"); });
    test::equal(files.length(), 1);
    test::match(files[0], R"(^backstreet-1v1-[A-Z]{4}-\d{8}-\d{6}-seed4242\.log\.jsonl$)");
    const auto log = league::parseLog(base::readTextFile(league::joinPath(logDir, files[0])));
    test::equal(log->header["seed"], 4242);
    test::equal(log->end["winner"], "B");
    test::equal(log->end["aborted"], false);
    test::ok(log->windows.some(
                 [](base::Json w) { return !w["c"].isNullish() && w["c"].asArray().some([](base::Json command) { return command[0] == 0; }); }),
             "the human's commands are in the log");
    const auto replay = league::replayMatch(league::loadContent("backstreet", "1v1"), log);
    test::deepEqual(replay->problems, base::Array<std::string>{});
    test::equal(replay->ok, true);
    test::equal(replay->winner, std::string("B"));
    a->close();
  } catch (...) {
    server->close();
    rmSync(logDir);
    throw;
  }
  server->close();
  rmSync(logDir);
}

CL_TEST("match: an aborted match completes its window, so its log replays too") {
  const std::string logDir = mkdtempSync(league::joinPath(tmpdir(), "cyberlane-server-"));
  const auto clock = base::create<ManualClock>();
  const auto server = startServer(base::make<ServerOptions>({
      .port = 0,
      .clock = clock,
      .loading = base::make<LoadingTimesPatch>({.countdownMs = 0}),
      .logDir = base::Null<std::string>(logDir),
      .log = quiet,
  }));
  try {
    const auto a = connect(server->wsUrl);
    a->send(json({{"t", "create"}, {"mode", "4v4"}, {"map", "district"}}));
    a->until([&] { return a->room != base::none; });
    a->send(json({{"t", "start"}}));
    a->until([&] { return a->loading && a->loading->phase == protocol::MatchLoadingPhase::running; }, 30000, "the clock");
    // Twenty seconds of match time and half a window more: the commands and the leave come inside window 200.
    clock->advance(20000 + 1.5 * TICK_MS);
    test::equal(a->flush(), 601);
    a->cmd(json({{"type", "move"}, {"x", 40}, {"y", 60}}));
    a->cmd(json({{"type", "move"}, {"x", 41}, {"y", 61}}));
    a->until([&] { return a->count("ack") >= 2; }, 30000, "acks");
    a->send(json({{"t", "leave"}}));
    a->until([&] { return !a->last("lobby").isUndefined(); }, 5000, "left");
    sleep(20);
    const auto files = base::readDir(logDir);
    test::equal(files.length(), 1);
    const auto log = league::parseLog(base::readTextFile(league::joinPath(logDir, files[0])));
    test::equal(log->end["aborted"], true);
    test::equal(base::mod(log->end["tick"].asNumber(), 3), 0, "stopped on a window boundary");
    const auto replay = league::replayMatch(league::loadContent("district", "4v4"), log);
    test::deepEqual(replay->problems, base::Array<std::string>{});
    a->close();
  } catch (...) {
    server->close();
    rmSync(logDir);
    throw;
  }
  server->close();
  rmSync(logDir);
}

CL_TEST("reconnect: the same token lands on the same seat with a full view; another token does not") {
  const auto server = startServer(base::make<ServerOptions>({.port = 0, .speed = 3, .log = quiet}));
  try {
    const auto a = connect(server->wsUrl, "Ann");
    a->send(json({{"t", "create"}, {"mode", "2v2"}, {"map", "backstreet"}}));
    a->until([&] { return a->room != base::none; });
    const auto b = connect(server->wsUrl, "Ben");
    b->send(json({{"t", "join"}, {"code", a->room->code}}));
    b->until([&] { return b->room != base::none; });
    b->send(json({{"t", "seat"}, {"seat", 3}}));
    b->until([&] { return b->room && b->room->you == 3; });
    a->send(json({{"t", "start"}}));
    b->until([&] { return b->views.length() > 3; }, 5000, "b plays");
    const std::string token = b->token;
    b->ws->terminate();
    a->until([&] { return a->room && a->room->seats[3]->human && !a->room->seats[3]->human->connected; }, 5000, "a sees b disconnected");
    const double tickGone = a->view() ? a->view()->tick : 0;

    const auto b2 = connect(server->wsUrl, "Ben", token);
    test::equal(b2->token, token);
    b2->until([&] { return b2->start != base::none; }, 5000, "start again");
    test::equal(b2->start->seat, 3);
    b2->until([&] { return b2->views.length() > 0; }, 5000, "views again");
    const auto firstView = b2->received.find([](auto r) { return r->msg["t"] == "view"; });
    test::equal(firstView->msg["key"], true, "the first view after a reconnect is complete");
    test::equal(b2->view()->seat, 3);
    test::ok((b2->view() ? b2->view()->tick : 0) > tickGone);
    const double n = b2->cmd(json({{"type", "move"}, {"x", 200}, {"y", 42}}));
    b2->until([&] { return b2->received.some([&](auto r) { return r->msg["t"] == "ack" && r->msg["n"] == n; }); }, 5000, "ack after reconnect");
    a->until([&] { return a->room && a->room->seats[3]->human && a->room->seats[3]->human->connected; }, 5000, "a sees b back");

    const auto stranger = connect(server->wsUrl, "Eve", base::repeat("x", 24));
    test::notEqual(stranger->token, token);
    stranger->cmd(json({{"type", "stop"}}));
    stranger->until([&] { return stranger->errors().includes("notInRoom"); }, 5000, "a made-up token is a new session");
    a->close();
    b2->close();
    stranger->close();
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

CL_TEST("bots: a server-side bot receives the canonical wire view a remote client reconstructs") {
  const base::Array<base::Ref<sim::PlayerView>> seen;
  class Spy : public bots::Bot {
   public:
    explicit Spy(base::Array<base::Ref<sim::PlayerView>> seen) : seen(seen) {}
    base::Array<sim::Command> onWindow(base::Ref<sim::PlayerView> view) override {
      seen.push(view);
      return {base::make<sim::CommandMove>({.x = 60, .y = 42})};
    }

   private:
    base::Array<base::Ref<sim::PlayerView>> seen;
  };
  bots::BOT_TYPES().set("spy", [=](base::Ref<bots::BotInit>) { return base::create<Spy>(seen); });
  try {
    const auto match = base::create<LiveMatch>(base::make<LiveMatchOptions>({
        .content = league::loadContent("backstreet", "1v1"),
        .seed = 1,
        .seats = {base::make<SeatPlanBot>({.bot = "spy", .lane = "mid"}), base::make<SeatPlanBot>({.bot = "laner", .lane = "mid"})},
    }));
    match->start();
    match->advance(300);
    match->stop();
    test::ok(seen.length() >= 100);
    for (const auto& view : seen) {
      test::equal(base::stringify(protocol::roundDeep(base::toJson(view))), base::stringify(view), "numbers are rounded like on the wire");
      for (double i = 1; i < view->entities.length(); i++)
        test::ok(view->entities[i - 1]->id < view->entities[i]->id, "sorted by handle like on the wire");
    }
    test::ok(match->stats->commands > 50);
  } catch (...) {
    bots::BOT_TYPES().del("spy");
    throw;
  }
  bots::BOT_TYPES().del("spy");
}

}  // namespace cl::server
