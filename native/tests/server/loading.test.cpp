#include "base/test.h"
#include "server/match.h"
#include "server/server.h"
#include "tests/server/clock.h"
#include "tests/server/helpers.h"

namespace cl::server {
namespace {
using Phase = protocol::MatchLoadingPhase;

void quiet(std::string) {}

struct TwoHumansResult {
  std::string url;
  base::Ref<ManualClock> clock;
  base::Ref<TestClient> a;
  base::Ref<TestClient> b;
  base::Fn<base::Ref<LiveMatch>()> match;
  base::Fn<void()> close;
  ~TwoHumansResult() { close(); }
};

/** A 2v2 on Backstreet with two humans who do not say `ready` by themselves: Ann on seat 0, Ben on seat 3. */
TwoHumansResult twoHumans(double stallMs, double capMs = 600000, double progressStep = 0) {
  const auto clock = base::create<ManualClock>();
  const auto live = base::create<base::Ref<LiveMatch>>();
  const auto server = startServer(base::make<ServerOptions>({
      .port = 0,
      .clock = clock,
      .loading = base::make<LoadingTimesPatch>({.stallMs = stallMs, .capMs = capMs, .countdownMs = 3000, .step = progressStep}),
      .hooks = base::make<ServerHooks>({.matchStart = [live](base::Ref<Room>, base::Ref<LiveMatch> m) { *live = m; }}),
      .log = quiet,
  }));
  const auto a = connect(server->wsUrl, "Ann", base::none, false);
  a->send(json({{"t", "create"}, {"mode", "2v2"}, {"map", "backstreet"}}));
  a->until([&] { return a->room != base::none; });
  const auto b = connect(server->wsUrl, "Ben", base::none, false);
  b->send(json({{"t", "join"}, {"code", a->room->code}}));
  b->until([&] { return b->room != base::none; });
  b->send(json({{"t", "seat"}, {"seat", 3}}));
  b->until([&] { return b->room && b->room->you == 3; });
  a->send(json({{"t", "start"}}));
  a->until([&] { return a->loading && b->loading; }, 5000, "the loading status");
  return {server->wsUrl,
          clock,
          a,
          b,
          [live] { return *live; },
          [a, b, server] {
            a->close();
            b->close();
            server->close();
          }};
}

base::Json phaseAndMs(base::Ref<TestClient> c) {
  return json({{"phase", base::str(c->loading->phase)}, {"ms", c->loading->ms}});
}

bool running(base::Ref<TestClient> c) {
  return c->loading && c->loading->phase == Phase::running;
}
}  // namespace

CL_TEST("loading: the clock waits for every human, counts down, and the first wave leaves 26 s after it") {
  const auto [url, clock, a, b, match, close] = twoHumans(60000);
  test::deepEqual(
      a->loading,
      base::make<protocol::MatchLoading>({.phase = Phase::loading, .ms = 60000, .progress = {0, 1, 1, 0}, .ready = {false, true, true, false}}),
      "bots are ready at once");
  test::deepEqual(a->views.map([](auto v) { return v->tick; }), base::Array<double>{0},
                  "the start's view arrives at once, to be drawn behind the loading screen");
  const auto n = a->cmd(json({{"type", "move"}, {"x", 40}, {"y", 40}}));
  a->until([&] { return a->received.some([&](auto r) { return r->msg["t"] == "error" && r->msg["n"] == n && r->msg["code"] == "notRunning"; }); },
           5000, "a command before the clock refused");

  b->send(json({{"t", "loading"}, {"progress", 0.4}}));
  a->until([&] { return a->loading->progress[3] == 0.4; }, 5000, "Ben's progress at Ann");
  a->send(json({{"t", "ready"}}));
  b->until([&] { return b->loading->ready[0]; }, 5000, "Ann ready at Ben");
  // Thirty seconds of loading: the match stands at tick 0 and sends nothing.
  clock->advance(30000);
  test::equal(match()->world->tick, 0);
  test::equal(a->flush(), 0);
  test::equal(a->loading->phase, Phase::loading);

  b->send(json({{"t", "ready"}}));
  a->until([&] { return a->loading->phase == Phase::countdown; }, 5000, "the countdown");
  test::equal(a->loading->ms, 3000);
  clock->advance(2999);
  test::equal(match()->world->tick, 0, "nothing runs during the countdown");
  clock->advance(1);
  a->until([&] { return running(a) && running(b); }, 5000, "the clock for both");
  // Bots answer the clock's first view; the humans had it already and get the next window's.
  test::deepEqual(a->views.map([](auto v) { return v->tick; }), base::Array<double>{0});
  const auto started = clock->now();
  base::Null<double> firstDrone = base::none;
  while (firstDrone == base::none) {
    clock->advance(100);
    const auto tick = base::floor(match()->world->tick / 3) * 3;
    a->until(
        [&] {
          const auto view = a->view();
          return (view ? view->tick : -1) >= tick;
        },
        30000, base::cat("the view of tick ", tick));
    const auto view = a->view();
    if (view && view->entities.some([](auto e) { return e->kind == sim::EntityViewKind::drone; })) firstDrone = view->tick;
    test::ok(clock->now() - started < 40000, "a Drone within 40 s");
  }
  // The wave leaves in the step from tick 780 (26 s); the view of that window, at tick 783, is the first to show it.
  test::equal(firstDrone, 26 * 30 + 3, "the first wave leaves at 26 s of the match clock, counted from the end of the countdown");
  test::ok(base::abs(clock->now() - started - 26100) <= 100, base::cat("seen ", clock->now() - started, " ms after the clock started"));
}

CL_TEST("loading: a player whose loading moves on is waited for past the stall time, until it stops") {
  const auto [url, clock, a, b, match, close] = twoHumans(10000);
  a->send(json({{"t", "ready"}}));
  b->until([&] { return b->loading->ready[0]; }, 5000, "Ann ready");
  for (double step = 1; step <= 5; step++) {
    clock->advance(5000);
    b->send(json({{"t", "loading"}, {"progress", step / 10}}));
    a->until([&] { return a->loading->progress[3] == step / 10; }, 5000, base::cat("Ben at ", step * 10, " %"));
  }
  // 25 s of a large download: still waited for, and at the latest 10 s after Ben's last step the match starts.
  test::deepEqual(phaseAndMs(a), json({{"phase", "loading"}, {"ms", 10000}}));
  clock->advance(9999);
  a->flush();
  test::equal(a->loading->phase, Phase::loading);
  clock->advance(1);
  a->until([&] { return a->loading->phase == Phase::countdown; }, 5000, "the countdown without Ben");
  test::deepEqual(a->loading->ready, base::Array<bool>{true, true, true, false});
}

CL_TEST("loading: the cap ends the wait even for a player whose loading still moves on") {
  const auto [url, clock, a, b, match, close] = twoHumans(10000, 40000);
  a->send(json({{"t", "ready"}}));
  b->until([&] { return b->loading->ready[0]; }, 5000, "Ann ready");
  for (double step = 1; step <= 7; step++) {
    clock->advance(5000);
    b->send(json({{"t", "loading"}, {"progress", step / 10}}));
    a->until([&] { return a->loading->progress[3] == step / 10; }, 5000, base::cat("Ben at ", step * 10, " %"));
  }
  test::deepEqual(phaseAndMs(a), json({{"phase", "loading"}, {"ms", 5000}}));
  clock->advance(4999);
  b->send(json({{"t", "loading"}, {"progress", 0.8}}));
  a->until([&] { return a->loading->progress[3] == 0.8; }, 5000, "Ben at 80 %");
  test::equal(a->loading->phase, Phase::loading);
  clock->advance(1);
  a->until([&] { return a->loading->phase == Phase::countdown; }, 5000, "the countdown at the cap");
}

CL_TEST("loading: after the stall time the match starts without the player still loading, who joins when done") {
  const auto [url, clock, a, b, match, close] = twoHumans(10000);
  a->send(json({{"t", "ready"}}));
  b->until([&] { return b->loading->ready[0]; }, 5000, "Ann ready");
  clock->advance(10000);
  a->until([&] { return a->loading->phase == Phase::countdown; }, 5000, "the countdown without Ben");
  test::deepEqual(a->loading->ready, base::Array<bool>{true, true, true, false});
  clock->advance(3000);
  a->until([&] { return running(a); }, 5000, "the clock");
  clock->advance(1000 + 10);
  test::equal(match()->world->tick, 30);
  b->until(
      [&] {
        const auto view = b->view();
        return (view ? view->tick : 0) >= 30;
      },
      5000, "Ben's views while he still loads");
  b->send(json({{"t", "ready"}}));
  const auto n = b->cmd(json({{"type", "stop"}}));
  b->until([&] { return b->received.some([&](auto r) { return r->msg["t"] == "ack" && r->msg["n"] == n; }); }, 5000, "Ben plays once loaded");
  test::deepEqual(b->errors(), base::Array<std::string>{});
}

CL_TEST("loading: a reconnect while the others load is waited for again; one in the countdown keeps the countdown") {
  const auto [url, clock, a, b, match, close] = twoHumans(60000);
  // Ben is ready, then his page reloads: the new page loads again and the match waits for it.
  b->send(json({{"t", "ready"}}));
  a->until([&] { return a->loading->ready[3]; }, 5000, "Ben ready");
  b->ws->terminate();
  const auto benGone = [&] {
    return a->room && a->room->seats[3]->human && !a->room->seats[3]->human->connected;
  };
  a->until(benGone, 5000, "Ben gone");
  const auto b2 = connect(url, "Ben", b->token, false);
  b2->until([&] { return b2->start && b2->views.length() == 1 && b2->loading; }, 5000, "start, view and status again");
  test::equal(b2->start->seat, 3);
  test::equal(b2->views[0]->tick, 0);
  test::equal(b2->loading->ready[3], false, "the new page has not loaded yet");
  a->send(json({{"t", "ready"}}));
  a->until([&] { return a->loading->ready[0]; }, 5000, "Ann ready");
  clock->advance(5000);
  test::equal(a->loading->phase, Phase::loading, "the match waits for Ben's new page");
  b2->send(json({{"t", "ready"}}));
  a->until([&] { return a->loading->phase == Phase::countdown; }, 5000, "the countdown");

  // A reconnect in the countdown: the countdown goes on, the new page learns how much of it is left.
  clock->advance(1000);
  b2->ws->terminate();
  a->until(benGone, 5000, "Ben gone again");
  const auto b3 = connect(url, "Ben", b->token, false);
  b3->until([&] { return b3->start && b3->views.length() == 1 && b3->loading; }, 5000, "start, view and status in the countdown");
  test::deepEqual(phaseAndMs(b3), json({{"phase", "countdown"}, {"ms", 2000}}));
  clock->advance(2000);
  b3->until([&] { return running(b3); }, 5000, "the clock on time");
  clock->advance(110);
  test::equal(match()->world->tick, 3);
  b3->until(
      [&] {
        const auto view = b3->view();
        return view && view->tick == 3;
      },
      5000, "Ben's next view");
  b2->close();
  b3->close();
}

/** Ben reports progress and the server has read it. */
static void report(base::Ref<TestClient> ben, double progress) {
  ben->send(json({{"t", "loading"}, {"progress", progress}}));
  ben->flush();
}

CL_TEST("loading: a bar that falls and rises again is not waited for") {
  const auto [url, clock, a, b, match, close] = twoHumans(10000);
  a->send(json({{"t", "ready"}}));
  b->until([&] { return b->loading->ready[0]; }, 5000, "Ann ready");
  report(b, 0.4);
  for (double i = 0; i < 4; i++) {
    clock->advance(2400);
    report(b, 0.1);
    report(b, 0.4);
  }
  test::deepEqual(phaseAndMs(a), json({{"phase", "loading"}, {"ms", 10000}}), "nothing new since the first report");
  test::equal(b->loading->progress[3], 0.4, "loading never goes backwards");
  clock->advance(400);
  a->until([&] { return a->loading->phase == Phase::countdown; }, 5000, "the countdown without Ben");
}

CL_TEST("loading: where steps are asked for, a crawl of one percent at a time is not waited for") {
  const auto [url, clock, a, b, match, close] = twoHumans(10000, 180000, 0.05);
  a->send(json({{"t", "ready"}}));
  b->until([&] { return b->loading->ready[0]; }, 5000, "Ann ready");
  // 5 % in 8 s: waited for anew.
  for (double percent = 1; percent <= 5; percent++) {
    clock->advance(1600);
    report(b, percent / 100);
  }
  a->flush();
  test::deepEqual(phaseAndMs(a), json({{"phase", "loading"}, {"ms", 10000}}));
  // 1 % every 3 s: 8 % when the 10 s are over.
  for (double percent = 6; percent <= 8; percent++) {
    clock->advance(3000);
    report(b, percent / 100);
  }
  a->flush();
  test::equal(a->loading->phase, Phase::loading);
  test::equal(a->loading->progress[3], 0.08, "shown to the others all the same");
  clock->advance(1000);
  a->until([&] { return a->loading->phase == Phase::countdown; }, 5000, "the countdown without Ben");
}

CL_TEST("loading: whoever reconnects again and again is waited for anew once") {
  const auto [url, clock, a, b, match, close] = twoHumans(10000);
  a->send(json({{"t", "ready"}}));
  b->until([&] { return b->loading->ready[0]; }, 5000, "Ann ready");
  auto ben = b;
  const auto again = [&] {
    const auto next = connect(url, "Ben", ben->token, false);
    next->until([&] { return next->start && next->loading; }, 5000, "the loading screen again");
    ben = next;
    a->flush();
  };
  clock->advance(8000);
  again();
  test::deepEqual(phaseAndMs(a), json({{"phase", "loading"}, {"ms", 10000}}), "the new page loads from the start");
  report(ben, 0.3);
  clock->advance(8000);
  again();
  report(ben, 0.3);
  a->flush();
  test::equal(a->loading->ready[3], false);
  test::equal(a->loading->phase, Phase::loading);
  clock->advance(2000);
  a->until([&] { return a->loading->phase == Phase::countdown; }, 5000, "the countdown without Ben");
  ben->close();
}

}  // namespace cl::server
